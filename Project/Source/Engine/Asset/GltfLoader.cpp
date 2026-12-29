#include "GltfLoader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string_view>

#include "Math/TransformMatrix.h"
#include "Serialization/Json.h"

namespace Engine {

namespace {

	constexpr uint32_t kGlbMagic = 0x46546C67;     // "glTF"
	constexpr uint32_t kGlbChunkJson = 0x4E4F534A; // "JSON"
	constexpr uint32_t kGlbChunkBin = 0x004E4942;  // "BIN\0"

	// glTF の componentType
	constexpr int32_t kByte = 5120;
	constexpr int32_t kUnsignedByte = 5121;
	constexpr int32_t kShort = 5122;
	constexpr int32_t kUnsignedShort = 5123;
	constexpr int32_t kUnsignedInt = 5125;
	constexpr int32_t kFloat = 5126;

	// glTF の primitive の mode
	constexpr int32_t kModeTriangles = 4;
	constexpr int32_t kModeTriangleStrip = 5;
	constexpr int32_t kModeTriangleFan = 6;

	// UTF-8 の文字列から、ファイルのパスを作る（日本語のパスでも開けるように）
	std::filesystem::path ToPath(const std::string& utf8) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
	}

	bool ReadFileBytes(const std::string& filePath, std::vector<uint8_t>& out) {
		std::ifstream file(ToPath(filePath), std::ios::binary);
		if (!file.is_open()) {
			return false;
		}
		file.seekg(0, std::ios::end);
		const std::streamoff size = file.tellg();
		if (size < 0) {
			return false;
		}
		file.seekg(0, std::ios::beg);
		out.resize(static_cast<size_t>(size));
		if (size > 0) {
			file.read(reinterpret_cast<char*>(out.data()), size);
		}
		return static_cast<bool>(file) || file.eof();
	}

	// フォルダのパスとファイル名をつなぐ
	std::string JoinPath(const std::string& directory, const std::string& relative) {
		if (directory.empty()) {
			return relative;
		}
		const char last = directory.back();
		if (last == '/' || last == '\\') {
			return directory + relative;
		}
		return directory + "/" + relative;
	}

	// パスからフォルダの部分を取り出す（"a/b/c.glb" → "a/b"）
	std::string DirectoryOf(const std::string& filePath) {
		const size_t slash = filePath.find_last_of("/\\");
		return slash == std::string::npos ? std::string() : filePath.substr(0, slash);
	}

	int HexValue(char c) {
		if (c >= '0' && c <= '9') { return c - '0'; }
		if (c >= 'a' && c <= 'f') { return c - 'a' + 10; }
		if (c >= 'A' && c <= 'F') { return c - 'A' + 10; }
		return -1;
	}

	// URI の %xx を元の文字に戻す（"my%20model.bin" → "my model.bin"）
	std::string DecodePercent(const std::string& uri) {
		std::string result;
		result.reserve(uri.size());
		for (size_t i = 0; i < uri.size(); ++i) {
			if (uri[i] == '%' && i + 2 < uri.size()) {
				const int high = HexValue(uri[i + 1]);
				const int low = HexValue(uri[i + 2]);
				if (high >= 0 && low >= 0) {
					result.push_back(static_cast<char>(high * 16 + low));
					i += 2;
					continue;
				}
			}
			result.push_back(uri[i]);
		}
		return result;
	}

	// "data:..." の URI を、バイト列に戻す。data URI でなければ false
	bool DecodeDataUri(const std::string& uri, std::vector<uint8_t>& out, std::string* mimeType, bool& valid) {
		valid = true;
		if (uri.rfind("data:", 0) != 0) {
			return false;
		}
		const size_t comma = uri.find(',');
		if (comma == std::string::npos) {
			valid = false;
			return true;
		}
		const std::string header = uri.substr(5, comma - 5); // "image/png;base64" など
		const bool base64 = header.size() >= 7 && header.compare(header.size() - 7, 7, ";base64") == 0;
		if (mimeType != nullptr) {
			*mimeType = header.substr(0, header.find(';'));
		}
		const std::string payload = uri.substr(comma + 1);
		if (base64) {
			valid = DecodeBase64(payload, out);
		} else {
			const std::string text = DecodePercent(payload);
			out.assign(text.begin(), text.end());
		}
		return true;
	}

	// ---- JSON から値を取り出す（なければ fallback） ----

	int32_t GetInt(const JsonValue& object, std::string_view key, int32_t fallback) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsNumber()) ? static_cast<int32_t>(value->AsNumber()) : fallback;
	}

	size_t GetSize(const JsonValue& object, std::string_view key, size_t fallback) {
		const JsonValue* value = object.Find(key);
		if (value == nullptr || !value->IsNumber() || value->AsNumber() < 0.0) {
			return fallback;
		}
		return static_cast<size_t>(value->AsNumber());
	}

	float GetFloat(const JsonValue& object, std::string_view key, float fallback) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsNumber()) ? static_cast<float>(value->AsNumber()) : fallback;
	}

	std::string GetString(const JsonValue& object, std::string_view key) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsString()) ? value->AsString() : std::string();
	}

	bool GetBool(const JsonValue& object, std::string_view key, bool fallback) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsBool()) ? value->AsBool() : fallback;
	}

	// 配列のメンバーを返す（なければ、または配列でなければ nullptr）
	const JsonValue* FindArray(const JsonValue& object, std::string_view key) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsArray()) ? value : nullptr;
	}

	const JsonValue* FindObject(const JsonValue& object, std::string_view key) {
		const JsonValue* value = object.Find(key);
		return (value != nullptr && value->IsObject()) ? value : nullptr;
	}

	// 配列の数値を、count 個まで読む（足りない分はそのまま）
	void ReadNumbers(const JsonValue* array, float* out, size_t count) {
		if (array == nullptr || !array->IsArray()) {
			return;
		}
		const size_t n = (std::min)(count, array->Size());
		for (size_t i = 0; i < n; ++i) {
			out[i] = static_cast<float>(array->At(i).AsNumber(out[i]));
		}
	}

	// 配列の中に、文字列 name があるか
	bool ArrayContains(const JsonValue* array, std::string_view name) {
		if (array == nullptr) {
			return false;
		}
		for (size_t i = 0; i < array->Size(); ++i) {
			if (array->At(i).IsString() && array->At(i).AsString() == name) {
				return true;
			}
		}
		return false;
	}

	// ---- アクセサ（バッファの中の、頂点の位置などの並び） ----

	int32_t ComponentCountOf(const std::string& type) {
		if (type == "SCALAR") { return 1; }
		if (type == "VEC2") { return 2; }
		if (type == "VEC3") { return 3; }
		if (type == "VEC4") { return 4; }
		if (type == "MAT2") { return 4; }
		if (type == "MAT3") { return 9; }
		if (type == "MAT4") { return 16; }
		return 0;
	}

	size_t ComponentSizeOf(int32_t componentType) {
		switch (componentType) {
		case kByte:
		case kUnsignedByte: return 1;
		case kShort:
		case kUnsignedShort: return 2;
		case kUnsignedInt:
		case kFloat: return 4;
		default: return 0;
		}
	}

	// 1つの値を読む（normalized のときは 0〜1 / -1〜1 に直す）
	double ReadComponent(const uint8_t* p, int32_t componentType, bool normalized) {
		switch (componentType) {
		case kFloat: {
			float value = 0.0f;
			std::memcpy(&value, p, sizeof(value));
			return value;
		}
		case kUnsignedByte: {
			const double value = p[0];
			return normalized ? value / 255.0 : value;
		}
		case kByte: {
			const double value = static_cast<int8_t>(p[0]);
			return normalized ? (std::max)(value / 127.0, -1.0) : value;
		}
		case kUnsignedShort: {
			uint16_t value = 0;
			std::memcpy(&value, p, sizeof(value));
			return normalized ? value / 65535.0 : value;
		}
		case kShort: {
			int16_t value = 0;
			std::memcpy(&value, p, sizeof(value));
			return normalized ? (std::max)(value / 32767.0, -1.0) : value;
		}
		case kUnsignedInt: {
			uint32_t value = 0;
			std::memcpy(&value, p, sizeof(value));
			return normalized ? value / 4294967295.0 : value;
		}
		default:
			return 0.0;
		}
	}

	// 読み込み中の状態
	struct Context {
		Context(const JsonValue& rootValue, const std::string& directoryPath, GltfModelData& output)
			: root(rootValue), directory(directoryPath), out(output) {}

		const JsonValue& root;
		std::string directory;
		std::vector<std::vector<uint8_t>> buffers;
		GltfModelData& out;
		float mirrorX = 1.0f; // 座標を直すときに、X に掛ける値
		float mirrorZ = -1.0f; // 同じく Z に掛ける値（どちらか一方が -1）
		std::string error;

		bool Fail(const std::string& message) {
			if (error.empty()) {
				error = message;
			}
			return false;
		}

		const JsonValue* Item(std::string_view arrayName, int32_t index) const {
			const JsonValue* array = FindArray(root, arrayName);
			if (array == nullptr || index < 0 || static_cast<size_t>(index) >= array->Size()) {
				return nullptr;
			}
			const JsonValue& item = array->At(static_cast<size_t>(index));
			return item.IsObject() ? &item : nullptr;
		}
	};

	// bufferView の、バッファの中の範囲を求める
	bool GetBufferView(Context& ctx, int32_t viewIndex, const uint8_t*& data, size_t& length, size_t& stride) {
		const JsonValue* view = ctx.Item("bufferViews", viewIndex);
		if (view == nullptr) {
			return ctx.Fail("bufferView " + std::to_string(viewIndex) + " がありません");
		}
		const int32_t bufferIndex = GetInt(*view, "buffer", -1);
		if (bufferIndex < 0 || static_cast<size_t>(bufferIndex) >= ctx.buffers.size()) {
			return ctx.Fail("bufferView " + std::to_string(viewIndex) + " のバッファがありません");
		}
		const std::vector<uint8_t>& buffer = ctx.buffers[static_cast<size_t>(bufferIndex)];
		const size_t offset = GetSize(*view, "byteOffset", 0);
		length = GetSize(*view, "byteLength", 0);
		stride = GetSize(*view, "byteStride", 0);
		if (offset > buffer.size() || length > buffer.size() - offset) {
			return ctx.Fail("bufferView " + std::to_string(viewIndex) + " が、バッファの外を指しています");
		}
		data = buffer.data() + offset;
		return true;
	}

	// アクセサを読み、要素ごとに components 個の値を並べて返す
	template <class T>
	bool ReadAccessor(Context& ctx, int32_t accessorIndex, std::vector<T>& out, int32_t& components) {
		const JsonValue* accessor = ctx.Item("accessors", accessorIndex);
		if (accessor == nullptr) {
			return ctx.Fail("accessor " + std::to_string(accessorIndex) + " がありません");
		}
		const size_t count = GetSize(*accessor, "count", 0);
		const int32_t componentType = GetInt(*accessor, "componentType", 0);
		const bool normalized = GetBool(*accessor, "normalized", false);
		components = ComponentCountOf(GetString(*accessor, "type"));
		const size_t componentSize = ComponentSizeOf(componentType);
		if (components == 0 || componentSize == 0) {
			return ctx.Fail("accessor " + std::to_string(accessorIndex) + " の型に対応していません");
		}
		const size_t comps = static_cast<size_t>(components);
		const size_t elementSize = comps * componentSize;
		out.assign(count * comps, T{});

		// 値の本体（bufferView がなければ、すべて 0。sparse で一部だけ書き換えることがある）
		const int32_t viewIndex = GetInt(*accessor, "bufferView", -1);
		if (viewIndex >= 0 && count > 0) {
			const uint8_t* data = nullptr;
			size_t length = 0;
			size_t stride = 0;
			if (!GetBufferView(ctx, viewIndex, data, length, stride)) {
				return false;
			}
			if (stride == 0) {
				stride = elementSize;
			}
			const size_t offset = GetSize(*accessor, "byteOffset", 0);
			if (offset > length || (count - 1) > (length - offset) / stride || (count - 1) * stride + elementSize > length - offset) {
				return ctx.Fail("accessor " + std::to_string(accessorIndex) + " が、bufferView の外を指しています");
			}
			for (size_t i = 0; i < count; ++i) {
				const uint8_t* element = data + offset + i * stride;
				for (size_t c = 0; c < comps; ++c) {
					out[i * comps + c] = static_cast<T>(ReadComponent(element + c * componentSize, componentType, normalized));
				}
			}
		}

		// sparse（一部の要素だけを、別の値に置き換える）
		if (const JsonValue* sparse = FindObject(*accessor, "sparse")) {
			const size_t sparseCount = GetSize(*sparse, "count", 0);
			const JsonValue* indices = FindObject(*sparse, "indices");
			const JsonValue* values = FindObject(*sparse, "values");
			if (indices == nullptr || values == nullptr) {
				return ctx.Fail("accessor " + std::to_string(accessorIndex) + " の sparse が不完全です");
			}
			const int32_t indexType = GetInt(*indices, "componentType", 0);
			const size_t indexSize = ComponentSizeOf(indexType);
			const uint8_t* indexData = nullptr;
			const uint8_t* valueData = nullptr;
			size_t indexLength = 0;
			size_t valueLength = 0;
			size_t unusedStride = 0;
			if (indexSize == 0 ||
				!GetBufferView(ctx, GetInt(*indices, "bufferView", -1), indexData, indexLength, unusedStride) ||
				!GetBufferView(ctx, GetInt(*values, "bufferView", -1), valueData, valueLength, unusedStride)) {
				return ctx.Fail("accessor " + std::to_string(accessorIndex) + " の sparse を読めません");
			}
			const size_t indexOffset = GetSize(*indices, "byteOffset", 0);
			const size_t valueOffset = GetSize(*values, "byteOffset", 0);
			if (indexOffset > indexLength || sparseCount > (indexLength - indexOffset) / indexSize ||
				valueOffset > valueLength || sparseCount > (valueLength - valueOffset) / elementSize) {
				return ctx.Fail("accessor " + std::to_string(accessorIndex) + " の sparse が、範囲の外を指しています");
			}
			for (size_t s = 0; s < sparseCount; ++s) {
				const size_t target = static_cast<size_t>(ReadComponent(indexData + indexOffset + s * indexSize, indexType, false));
				if (target >= count) {
					return ctx.Fail("accessor " + std::to_string(accessorIndex) + " の sparse の番号が、範囲の外です");
				}
				const uint8_t* element = valueData + valueOffset + s * elementSize;
				for (size_t c = 0; c < comps; ++c) {
					out[target * comps + c] = static_cast<T>(ReadComponent(element + c * componentSize, componentType, normalized));
				}
			}
		}
		return true;
	}

	// ---- 座標の変換（glTF の右手系 → このエンジンの左手系） ----

	Vector3 MirrorVector(const Context& ctx, const Vector3& v) {
		return { v.x * ctx.mirrorX, v.y, v.z * ctx.mirrorZ };
	}

	// 鏡に映した回転（回転軸を鏡に映し、回る向きを逆にする）
	Quaternion MirrorQuaternion(const Context& ctx, const Quaternion& q) {
		return { -q.x * ctx.mirrorX, -q.y, -q.z * ctx.mirrorZ, q.w };
	}

	// 行列を、鏡に映した座標での行列に直す（M・m・M。M は鏡の行列）
	Matrix4x4 MirrorMatrix(const Context& ctx, const Matrix4x4& m) {
		const float s[4] = { ctx.mirrorX, 1.0f, ctx.mirrorZ, 1.0f };
		Matrix4x4 result = m;
		for (int32_t row = 0; row < 4; ++row) {
			for (int32_t column = 0; column < 4; ++column) {
				result.m[row][column] = m.m[row][column] * s[row] * s[column];
			}
		}
		return result;
	}

	// glTF の matrix（列優先の16個の数）を、このエンジンの行列（行ベクトルに掛ける形）にする
	Matrix4x4 MatrixFromGltf(const float* values) {
		Matrix4x4 result{};
		for (int32_t i = 0; i < 16; ++i) {
			result.m[i / 4][i % 4] = values[i];
		}
		return result;
	}

	float Determinant3x3(const Matrix4x4& m) {
		return m.m[0][0] * (m.m[1][1] * m.m[2][2] - m.m[1][2] * m.m[2][1])
			- m.m[0][1] * (m.m[1][0] * m.m[2][2] - m.m[1][2] * m.m[2][0])
			+ m.m[0][2] * (m.m[1][0] * m.m[2][1] - m.m[1][1] * m.m[2][0]);
	}

	Vector3 NormalizeOr(const Vector3& v, const Vector3& fallback) {
		const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
		if (length <= 1.0e-8f) {
			return fallback;
		}
		return { v.x / length, v.y / length, v.z / length };
	}

	// sRGB の値（0〜1）を、リニアの値に直す
	float SrgbToLinear(float value) {
		const float v = (std::clamp)(value, 0.0f, 1.0f);
		return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
	}

	// トゥーンの境目を設定する（幅が 0 以下にならないようにする）
	void SetToonRange(GltfMaterial& material, float shadeMin, float shadeMax) {
		material.toonShadeMin = shadeMin;
		material.toonShadeMax = (std::max)(shadeMax, shadeMin + 1.0e-3f);
	}

	// ---- 読み込みの各段階 ----

	bool LoadBuffers(Context& ctx, const std::vector<uint8_t>* glbBin) {
		const JsonValue* buffers = FindArray(ctx.root, "buffers");
		if (buffers == nullptr) {
			return true;
		}
		ctx.buffers.resize(buffers->Size());
		for (size_t i = 0; i < buffers->Size(); ++i) {
			const JsonValue& buffer = buffers->At(i);
			const std::string uri = GetString(buffer, "uri");
			std::vector<uint8_t>& bytes = ctx.buffers[i];
			if (uri.empty()) {
				// GLB の BIN チャンク（最初のバッファだけ）
				if (i != 0 || glbBin == nullptr) {
					return ctx.Fail("buffer " + std::to_string(i) + " に uri がありません");
				}
				bytes = *glbBin;
			} else {
				bool valid = true;
				if (DecodeDataUri(uri, bytes, nullptr, valid)) {
					if (!valid) {
						return ctx.Fail("buffer " + std::to_string(i) + " の data URI を読めません");
					}
				} else {
					const std::string path = JoinPath(ctx.directory, DecodePercent(uri));
					if (!ReadFileBytes(path, bytes)) {
						return ctx.Fail("バッファのファイルを開けません: " + path);
					}
				}
			}
			const size_t byteLength = GetSize(buffer, "byteLength", 0);
			if (bytes.size() < byteLength) {
				return ctx.Fail("buffer " + std::to_string(i) + " が、byteLength より短いです");
			}
		}
		return true;
	}

	bool LoadImages(Context& ctx) {
		const JsonValue* images = FindArray(ctx.root, "images");
		if (images == nullptr) {
			return true;
		}
		ctx.out.images.resize(images->Size());
		for (size_t i = 0; i < images->Size(); ++i) {
			const JsonValue& image = images->At(i);
			GltfImage& result = ctx.out.images[i];
			result.name = GetString(image, "name");
			result.mimeType = GetString(image, "mimeType");
			const std::string uri = GetString(image, "uri");
			const int32_t viewIndex = GetInt(image, "bufferView", -1);
			if (viewIndex >= 0) {
				const uint8_t* data = nullptr;
				size_t length = 0;
				size_t stride = 0;
				if (!GetBufferView(ctx, viewIndex, data, length, stride)) {
					return false;
				}
				result.data.assign(data, data + length);
			} else if (!uri.empty()) {
				bool valid = true;
				if (DecodeDataUri(uri, result.data, &result.mimeType, valid)) {
					if (!valid) {
						ctx.out.warnings.push_back("image " + std::to_string(i) + " の data URI を読めません");
						result.data.clear();
					}
				} else {
					result.filePath = JoinPath(ctx.directory, DecodePercent(uri));
				}
			}
		}
		return true;
	}

	void LoadMaterials(Context& ctx) {
		const JsonValue* materials = FindArray(ctx.root, "materials");
		if (materials == nullptr) {
			return;
		}
		const size_t imageCount = ctx.out.images.size();
		ctx.out.materials.resize(materials->Size());
		for (size_t i = 0; i < materials->Size(); ++i) {
			const JsonValue& material = materials->At(i);
			GltfMaterial& result = ctx.out.materials[i];
			result.name = GetString(material, "name");

			if (const JsonValue* pbr = FindObject(material, "pbrMetallicRoughness")) {
				float color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
				ReadNumbers(FindArray(*pbr, "baseColorFactor"), color, 4);
				result.baseColor = { color[0], color[1], color[2], color[3] };
				result.roughness = GetFloat(*pbr, "roughnessFactor", 1.0f);
				if (const JsonValue* texture = FindObject(*pbr, "baseColorTexture")) {
					const JsonValue* textureInfo = ctx.Item("textures", GetInt(*texture, "index", -1));
					const int32_t source = textureInfo != nullptr ? GetInt(*textureInfo, "source", -1) : -1;
					if (source >= 0 && static_cast<size_t>(source) < imageCount) {
						result.baseColorImage = source;
					} else {
						ctx.out.warnings.push_back("マテリアル \"" + result.name + "\" のテクスチャの画像が見つかりません（このエンジンが読めない形式の可能性があります）");
					}
					if (GetInt(*texture, "texCoord", 0) != 0) {
						ctx.out.warnings.push_back("マテリアル \"" + result.name + "\" は 2 つめ以降の UV を使っています（1 つめの UV で描きます）");
					}
				}
			}

			const std::string alphaMode = GetString(material, "alphaMode");
			if (alphaMode == "MASK") {
				result.alphaMode = GltfAlphaMode::kMask;
			} else if (alphaMode == "BLEND") {
				result.alphaMode = GltfAlphaMode::kBlend;
			}
			result.alphaCutoff = GetFloat(material, "alphaCutoff", 0.5f);
			result.doubleSided = GetBool(material, "doubleSided", false);
			if (const JsonValue* extensions = FindObject(material, "extensions")) {
				result.unlit = extensions->Find("KHR_materials_unlit") != nullptr;

				// VRM 1.0 の MToon（境目は「光の当たり方 + shadingShift」を -1+toony 〜 1-toony の間でつなぐ）
				if (const JsonValue* mtoon = FindObject(*extensions, "VRMC_materials_mtoon")) {
					float shade[3] = { 1.0f, 1.0f, 1.0f };
					ReadNumbers(FindArray(*mtoon, "shadeColorFactor"), shade, 3);
					const float shift = GetFloat(*mtoon, "shadingShiftFactor", 0.0f);
					const float toony = GetFloat(*mtoon, "shadingToonyFactor", 0.9f);
					result.toon = true;
					result.shadeColor = { shade[0], shade[1], shade[2] };
					result.shadeUsesTexture = mtoon->Find("shadeMultiplyTexture") != nullptr;
					SetToonRange(result, -1.0f + toony - shift, 1.0f - toony - shift);
					// 輪郭線（outlineWidthMode: none / worldCoordinates / screenCoordinates）
					const std::string outlineMode = GetString(*mtoon, "outlineWidthMode");
					result.outlineMode = outlineMode == "worldCoordinates" ? GltfOutlineMode::kWorld
						: outlineMode == "screenCoordinates" ? GltfOutlineMode::kScreen : GltfOutlineMode::kNone;
					result.outlineWidth = GetFloat(*mtoon, "outlineWidthFactor", 0.0f);
					float outline[3] = { 0.0f, 0.0f, 0.0f };
					ReadNumbers(FindArray(*mtoon, "outlineColorFactor"), outline, 3);
					result.outlineColor = { outline[0], outline[1], outline[2] };
					result.outlineLightingMix = GetFloat(*mtoon, "outlineLightingMixFactor", 1.0f);
				}
			}
		}

		// VRM 0.x の MToon（ルートの extensions.VRM.materialProperties に、マテリアルの名前で書かれている）
		const JsonValue* rootExtensions = FindObject(ctx.root, "extensions");
		const JsonValue* vrm = rootExtensions != nullptr ? FindObject(*rootExtensions, "VRM") : nullptr;
		const JsonValue* properties = vrm != nullptr ? FindArray(*vrm, "materialProperties") : nullptr;
		if (properties == nullptr) {
			return;
		}
		for (size_t p = 0; p < properties->Size(); ++p) {
			const JsonValue& property = properties->At(p);
			if (!property.IsObject() || GetString(property, "shader") != "VRM/MToon") {
				continue;
			}
			const std::string name = GetString(property, "name");
			for (GltfMaterial& result : ctx.out.materials) {
				if (result.name != name || result.toon) {
					continue;
				}
				float shade[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
				float outline[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
				float shift = 0.0f;
				float toony = 0.9f;
				if (const JsonValue* vectors = FindObject(property, "vectorProperties")) {
					ReadNumbers(FindArray(*vectors, "_ShadeColor"), shade, 4);
					ReadNumbers(FindArray(*vectors, "_OutlineColor"), outline, 4);
				}
				if (const JsonValue* floats = FindObject(property, "floatProperties")) {
					shift = GetFloat(*floats, "_ShadeShift", 0.0f);
					toony = GetFloat(*floats, "_ShadeToony", 0.9f);
					// 輪郭線（_OutlineWidthMode: 0 なし・1 メートル・2 画面。_OutlineWidth は、どちらも 1/100 の値）
					const int32_t outlineMode = static_cast<int32_t>(GetFloat(*floats, "_OutlineWidthMode", 0.0f));
					result.outlineMode = outlineMode == 1 ? GltfOutlineMode::kWorld : outlineMode == 2 ? GltfOutlineMode::kScreen : GltfOutlineMode::kNone;
					result.outlineWidth = GetFloat(*floats, "_OutlineWidth", 0.0f) * 0.01f;
					result.outlineLightingMix = GetFloat(*floats, "_OutlineLightingMix", 1.0f);
				}
				result.outlineColor = { SrgbToLinear(outline[0]), SrgbToLinear(outline[1]), SrgbToLinear(outline[2]) };
				const JsonValue* textures = FindObject(property, "textureProperties");
				result.toon = true;
				// VRM 0.x の色は sRGB の値なので、リニアに直す
				result.shadeColor = { SrgbToLinear(shade[0]), SrgbToLinear(shade[1]), SrgbToLinear(shade[2]) };
				result.shadeUsesTexture = textures != nullptr && textures->Find("_ShadeTexture") != nullptr;
				// 境目: 光の当たり方が _ShadeShift で影の色、lerp(1, _ShadeShift, _ShadeToony) で明るい色
				SetToonRange(result, shift, 1.0f + (shift - 1.0f) * toony);
				break;
			}
		}
	}

	bool LoadNodes(Context& ctx) {
		const JsonValue* nodes = FindArray(ctx.root, "nodes");
		if (nodes == nullptr) {
			return true;
		}
		const size_t count = nodes->Size();
		ctx.out.nodes.resize(count);
		for (size_t i = 0; i < count; ++i) {
			const JsonValue& node = nodes->At(i);
			GltfNode& result = ctx.out.nodes[i];
			result.name = GetString(node, "name");
			result.mesh = GetInt(node, "mesh", -1);
			result.skin = GetInt(node, "skin", -1);

			if (const JsonValue* matrix = FindArray(node, "matrix")) {
				float values[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
				ReadNumbers(matrix, values, 16);
				result.localMatrix = MirrorMatrix(ctx, MatrixFromGltf(values));
				result.translate = { result.localMatrix.m[3][0], result.localMatrix.m[3][1], result.localMatrix.m[3][2] };
				result.hasMatrix = true;
			} else {
				float t[3] = { 0.0f, 0.0f, 0.0f };
				float r[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
				float s[3] = { 1.0f, 1.0f, 1.0f };
				ReadNumbers(FindArray(node, "translation"), t, 3);
				ReadNumbers(FindArray(node, "rotation"), r, 4);
				ReadNumbers(FindArray(node, "scale"), s, 3);
				result.translate = MirrorVector(ctx, { t[0], t[1], t[2] });
				result.rotate = MirrorQuaternion(ctx, { r[0], r[1], r[2], r[3] });
				result.scale = { s[0], s[1], s[2] };
				result.localMatrix = MakeAffineMatrixFromQuaternion(result.scale, result.rotate, result.translate);
			}

			if (const JsonValue* children = FindArray(node, "children")) {
				for (size_t c = 0; c < children->Size(); ++c) {
					const int32_t child = static_cast<int32_t>(children->At(c).AsNumber(-1.0));
					if (child < 0 || static_cast<size_t>(child) >= count) {
						return ctx.Fail("node " + std::to_string(i) + " の子の番号が、範囲の外です");
					}
					result.children.push_back(child);
				}
			}
		}

		// 親をつなぐ（親が 2 つあるノードは、不正なファイル）
		for (size_t i = 0; i < count; ++i) {
			for (int32_t child : ctx.out.nodes[i].children) {
				GltfNode& childNode = ctx.out.nodes[static_cast<size_t>(child)];
				if (childNode.parent >= 0 || static_cast<size_t>(child) == i) {
					return ctx.Fail("node " + std::to_string(child) + " に、親が 2 つあります");
				}
				childNode.parent = static_cast<int32_t>(i);
			}
		}

		// 根元から順に、ワールド行列を求める（循環していたら、不正なファイル）
		std::vector<uint8_t> visited(count, 0);
		std::vector<int32_t> stack;
		for (size_t i = 0; i < count; ++i) {
			if (ctx.out.nodes[i].parent < 0) {
				stack.push_back(static_cast<int32_t>(i));
			}
		}
		while (!stack.empty()) {
			const int32_t index = stack.back();
			stack.pop_back();
			GltfNode& node = ctx.out.nodes[static_cast<size_t>(index)];
			visited[static_cast<size_t>(index)] = 1;
			node.worldMatrix = node.parent < 0
				? node.localMatrix
				: Multiply(node.localMatrix, ctx.out.nodes[static_cast<size_t>(node.parent)].worldMatrix);
			for (int32_t child : node.children) {
				stack.push_back(child);
			}
		}
		if (std::find(visited.begin(), visited.end(), static_cast<uint8_t>(0)) != visited.end()) {
			return ctx.Fail("ノードの親子が、輪になっています");
		}
		return true;
	}

	bool LoadSkins(Context& ctx) {
		const JsonValue* skins = FindArray(ctx.root, "skins");
		if (skins == nullptr) {
			return true;
		}
		const size_t nodeCount = ctx.out.nodes.size();
		ctx.out.skins.resize(skins->Size());
		for (size_t i = 0; i < skins->Size(); ++i) {
			const JsonValue& skin = skins->At(i);
			GltfSkin& result = ctx.out.skins[i];
			result.name = GetString(skin, "name");
			result.skeleton = GetInt(skin, "skeleton", -1);
			if (const JsonValue* joints = FindArray(skin, "joints")) {
				for (size_t j = 0; j < joints->Size(); ++j) {
					const int32_t joint = static_cast<int32_t>(joints->At(j).AsNumber(-1.0));
					if (joint < 0 || static_cast<size_t>(joint) >= nodeCount) {
						return ctx.Fail("skin " + std::to_string(i) + " の骨の番号が、範囲の外です");
					}
					result.joints.push_back(joint);
				}
			}
			result.inverseBindMatrices.assign(result.joints.size(), MakeIdentity4x4());
			const int32_t accessor = GetInt(skin, "inverseBindMatrices", -1);
			if (accessor >= 0) {
				std::vector<float> values;
				int32_t components = 0;
				if (!ReadAccessor(ctx, accessor, values, components)) {
					return false;
				}
				if (components != 16 || values.size() / 16 < result.joints.size()) {
					return ctx.Fail("skin " + std::to_string(i) + " の inverseBindMatrices の数が合いません");
				}
				for (size_t j = 0; j < result.joints.size(); ++j) {
					result.inverseBindMatrices[j] = MirrorMatrix(ctx, MatrixFromGltf(&values[j * 16]));
				}
			}
		}
		return true;
	}

	bool LoadAnimations(Context& ctx) {
		const JsonValue* animations = FindArray(ctx.root, "animations");
		if (animations == nullptr) {
			return true;
		}
		const int32_t nodeCount = static_cast<int32_t>(ctx.out.nodes.size());
		bool warnedWeights = false;
		for (size_t a = 0; a < animations->Size(); ++a) {
			const JsonValue& animation = animations->At(a);
			if (!animation.IsObject()) {
				continue;
			}
			AnimationClip clip;
			clip.name = GetString(animation, "name");
			if (clip.name.empty()) {
				clip.name = "Animation" + std::to_string(a);
			}
			const JsonValue* channels = FindArray(animation, "channels");
			const JsonValue* samplers = FindArray(animation, "samplers");
			if (channels == nullptr || samplers == nullptr) {
				continue;
			}
			for (size_t c = 0; c < channels->Size(); ++c) {
				const JsonValue& channel = channels->At(c);
				const JsonValue* target = channel.IsObject() ? FindObject(channel, "target") : nullptr;
				if (target == nullptr) {
					continue;
				}
				const int32_t node = GetInt(*target, "node", -1);
				const std::string path = GetString(*target, "path");
				if (path == "weights") {
					if (!warnedWeights) {
						ctx.out.warnings.push_back("アニメーション \"" + clip.name + "\" の表情（モーフ）の動きは、まだ使いません");
						warnedWeights = true;
					}
					continue;
				}
				if (node < 0 || node >= nodeCount || (path != "translation" && path != "rotation" && path != "scale")) {
					continue;
				}
				const int32_t samplerIndex = GetInt(channel, "sampler", -1);
				if (samplerIndex < 0 || static_cast<size_t>(samplerIndex) >= samplers->Size() || !samplers->At(static_cast<size_t>(samplerIndex)).IsObject()) {
					return ctx.Fail("アニメーション \"" + clip.name + "\" の sampler の番号が、範囲の外です");
				}
				const JsonValue& sampler = samplers->At(static_cast<size_t>(samplerIndex));

				AnimationChannel result;
				result.node = node;
				result.path = path == "translation" ? AnimationPath::kTranslation : (path == "rotation" ? AnimationPath::kRotation : AnimationPath::kScale);
				const std::string interpolation = GetString(sampler, "interpolation");
				result.interpolation = interpolation == "STEP" ? AnimationInterpolation::kStep
					: (interpolation == "CUBICSPLINE" ? AnimationInterpolation::kCubicSpline : AnimationInterpolation::kLinear);

				int32_t components = 0;
				if (!ReadAccessor(ctx, GetInt(sampler, "input", -1), result.times, components)) {
					return false;
				}
				std::vector<float> values;
				if (!ReadAccessor(ctx, GetInt(sampler, "output", -1), values, components)) {
					return false;
				}
				const int32_t expected = result.path == AnimationPath::kRotation ? 4 : 3;
				const size_t stride = result.interpolation == AnimationInterpolation::kCubicSpline ? 3 : 1;
				if (components != expected || values.size() / static_cast<size_t>(components) < result.times.size() * stride) {
					return ctx.Fail("アニメーション \"" + clip.name + "\" のキーの数が合いません");
				}

				// このエンジンの座標に直す（ノードと同じ。スプラインの向きも、同じ直し方でよい）
				const size_t valueCount = result.times.size() * stride;
				result.values.resize(valueCount);
				for (size_t v = 0; v < valueCount; ++v) {
					const float* p = &values[v * static_cast<size_t>(components)];
					if (result.path == AnimationPath::kRotation) {
						const Quaternion q = MirrorQuaternion(ctx, { p[0], p[1], p[2], p[3] });
						result.values[v] = { q.x, q.y, q.z, q.w };
					} else if (result.path == AnimationPath::kTranslation) {
						const Vector3 t = MirrorVector(ctx, { p[0], p[1], p[2] });
						result.values[v] = { t.x, t.y, t.z, 0.0f };
					} else {
						result.values[v] = { p[0], p[1], p[2], 0.0f };
					}
				}
				clip.channels.push_back(std::move(result));
			}
			clip.ComputeDuration();
			if (!clip.channels.empty()) {
				ctx.out.animations.push_back(std::move(clip));
			}
		}
		return true;
	}

	// VRM 0.x の骨の名前を、VRM 1.0 の名前に直す（親指だけ、名前の付け方が違う）
	std::string HumanBoneNameFromVrm0(const std::string& name) {
		if (name == "leftThumbProximal") { return "leftThumbMetacarpal"; }
		if (name == "leftThumbIntermediate") { return "leftThumbProximal"; }
		if (name == "rightThumbProximal") { return "rightThumbMetacarpal"; }
		if (name == "rightThumbIntermediate") { return "rightThumbProximal"; }
		return name;
	}

	// 人型の骨の対応（VRM 1.0: VRMC_vrm、VRMA: VRMC_vrm_animation は { 名前: { node } }。VRM 0.x: VRM は [{ bone, node }]）
	void LoadHumanBones(Context& ctx) {
		const JsonValue* extensions = FindObject(ctx.root, "extensions");
		if (extensions == nullptr) {
			return;
		}
		const int32_t nodeCount = static_cast<int32_t>(ctx.out.nodes.size());
		auto add = [&](const std::string& name, int32_t node) {
			if (!name.empty() && node >= 0 && node < nodeCount) {
				ctx.out.humanBones.push_back({ name, node });
			}
		};
		for (const char* key : { "VRMC_vrm", "VRMC_vrm_animation" }) {
			const JsonValue* vrm = FindObject(*extensions, key);
			const JsonValue* humanoid = vrm != nullptr ? FindObject(*vrm, "humanoid") : nullptr;
			const JsonValue* bones = humanoid != nullptr ? FindObject(*humanoid, "humanBones") : nullptr;
			if (bones == nullptr) {
				continue;
			}
			for (size_t i = 0; i < bones->Size(); ++i) {
				if (bones->ValueAt(i).IsObject()) {
					add(bones->KeyAt(i), GetInt(bones->ValueAt(i), "node", -1));
				}
			}
			return;
		}
		const JsonValue* vrm0 = FindObject(*extensions, "VRM");
		const JsonValue* humanoid = vrm0 != nullptr ? FindObject(*vrm0, "humanoid") : nullptr;
		const JsonValue* bones = humanoid != nullptr ? FindArray(*humanoid, "humanBones") : nullptr;
		if (bones == nullptr) {
			return;
		}
		for (size_t i = 0; i < bones->Size(); ++i) {
			const JsonValue& bone = bones->At(i);
			if (bone.IsObject()) {
				add(HumanBoneNameFromVrm0(GetString(bone, "bone")), GetInt(bone, "node", -1));
			}
		}
	}

	// ---- 表情（VRM の expressions / blendShapeMaster） ----

	// VRM 0.x の表情の名前（presetName）→ VRM 1.0 の名前
	std::string ExpressionNameFromVrm0(const std::string& preset, const std::string& name) {
		static const std::pair<const char*, const char*> kNames[] = {
			{ "joy", "happy" }, { "angry", "angry" }, { "sorrow", "sad" }, { "fun", "relaxed" }, { "surprised", "surprised" },
			{ "a", "aa" }, { "i", "ih" }, { "u", "ou" }, { "e", "ee" }, { "o", "oh" },
			{ "blink", "blink" }, { "blink_l", "blinkLeft" }, { "blink_r", "blinkRight" }, { "neutral", "neutral" },
			{ "lookup", "lookUp" }, { "lookdown", "lookDown" }, { "lookleft", "lookLeft" }, { "lookright", "lookRight" },
		};
		std::string lower = preset;
		for (char& c : lower) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		for (const auto& [from, to] : kNames) {
			if (lower == from) {
				return to;
			}
		}
		return name.empty() ? preset : name; // 決まった名前でないもの: 付けた名前のまま
	}

	void LoadExpressions(Context& ctx) {
		const JsonValue* extensions = FindObject(ctx.root, "extensions");
		if (extensions == nullptr) {
			return;
		}
		const int32_t nodeCount = static_cast<int32_t>(ctx.out.nodes.size());
		// VRM 1.0: VRMC_vrm.expressions.preset / custom（名前 → { morphTargetBinds: [{ node, index, weight }] }）
		if (const JsonValue* vrm = FindObject(*extensions, "VRMC_vrm")) {
			const JsonValue* expressions = FindObject(*vrm, "expressions");
			for (const char* group : { "preset", "custom" }) {
				const JsonValue* items = expressions != nullptr ? FindObject(*expressions, group) : nullptr;
				for (size_t i = 0; items != nullptr && i < items->Size(); ++i) {
					const JsonValue& item = items->ValueAt(i);
					if (!item.IsObject()) {
						continue;
					}
					GltfExpression expression;
					expression.name = items->KeyAt(i);
					expression.isBinary = GetBool(item, "isBinary", false);
					expression.blocksBlink = GetString(item, "overrideBlink") == "block";
					expression.blocksMouth = GetString(item, "overrideMouth") == "block";
					const JsonValue* binds = FindArray(item, "morphTargetBinds");
					for (size_t b = 0; binds != nullptr && b < binds->Size(); ++b) {
						const JsonValue& bind = binds->At(b);
						const int32_t node = bind.IsObject() ? GetInt(bind, "node", -1) : -1;
						if (node < 0 || node >= nodeCount || ctx.out.nodes[static_cast<size_t>(node)].mesh < 0) {
							continue;
						}
						expression.binds.push_back({ ctx.out.nodes[static_cast<size_t>(node)].mesh, GetInt(bind, "index", -1), GetFloat(bind, "weight", 1.0f) });
					}
					ctx.out.expressions.push_back(std::move(expression));
				}
			}
			return;
		}
		// VRM 0.x: VRM.blendShapeMaster.blendShapeGroups（[{ name, presetName, binds: [{ mesh, index, weight（0〜100） }] }]）
		const JsonValue* vrm0 = FindObject(*extensions, "VRM");
		const JsonValue* master = vrm0 != nullptr ? FindObject(*vrm0, "blendShapeMaster") : nullptr;
		const JsonValue* groups = master != nullptr ? FindArray(*master, "blendShapeGroups") : nullptr;
		for (size_t i = 0; groups != nullptr && i < groups->Size(); ++i) {
			const JsonValue& item = groups->At(i);
			if (!item.IsObject()) {
				continue;
			}
			GltfExpression expression;
			expression.name = ExpressionNameFromVrm0(GetString(item, "presetName"), GetString(item, "name"));
			expression.isBinary = GetBool(item, "isBinary", false);
			const JsonValue* binds = FindArray(item, "binds");
			for (size_t b = 0; binds != nullptr && b < binds->Size(); ++b) {
				const JsonValue& bind = binds->At(b);
				if (bind.IsObject()) {
					expression.binds.push_back({ GetInt(bind, "mesh", -1), GetInt(bind, "index", -1), GetFloat(bind, "weight", 100.0f) / 100.0f });
				}
			}
			if (expression.name.empty() || expression.name == "unknown") {
				continue;
			}
			ctx.out.expressions.push_back(std::move(expression));
		}
	}

	// ---- 揺れもの（スプリングボーン） ----

	// { "x", "y", "z" } の形のベクトル（VRM 0.x）
	Vector3 ReadXyz(const JsonValue* object, const Vector3& fallback) {
		if (object == nullptr || !object->IsObject()) {
			return fallback;
		}
		return { GetFloat(*object, "x", fallback.x), GetFloat(*object, "y", fallback.y), GetFloat(*object, "z", fallback.z) };
	}

	// [x, y, z] の形のベクトル（VRM 1.0）
	Vector3 ReadVec3(const JsonValue* array, const Vector3& fallback) {
		float values[3] = { fallback.x, fallback.y, fallback.z };
		ReadNumbers(array, values, 3);
		return { values[0], values[1], values[2] };
	}

	// VRM 1.0: VRMC_springBone（colliders・colliderGroups・springs）
	void LoadSpringBonesVrm1(Context& ctx, const JsonValue& spring) {
		SpringBoneData& out = ctx.out.springBones;
		const int32_t nodeCount = static_cast<int32_t>(ctx.out.nodes.size());
		auto validNode = [&](int32_t node) { return node >= 0 && node < nodeCount; };

		// 当たり判定（ファイルの番号と合わせるため、使えないものも空のまま入れておき、最後に外す）
		std::vector<int32_t> colliderIndex; // ファイルの番号 → out.colliders の番号（使えなければ -1）
		if (const JsonValue* colliders = FindArray(spring, "colliders")) {
			for (size_t i = 0; i < colliders->Size(); ++i) {
				colliderIndex.push_back(-1);
				const JsonValue& item = colliders->At(i);
				const JsonValue* shape = item.IsObject() ? FindObject(item, "shape") : nullptr;
				const int32_t node = item.IsObject() ? GetInt(item, "node", -1) : -1;
				if (shape == nullptr || !validNode(node)) {
					continue;
				}
				SpringCollider collider;
				collider.node = node;
				if (const JsonValue* sphere = FindObject(*shape, "sphere")) {
					collider.shape = SpringColliderShape::kSphere;
					collider.offset = MirrorVector(ctx, ReadVec3(FindArray(*sphere, "offset"), { 0.0f, 0.0f, 0.0f }));
					collider.radius = GetFloat(*sphere, "radius", 0.0f);
				} else if (const JsonValue* capsule = FindObject(*shape, "capsule")) {
					collider.shape = SpringColliderShape::kCapsule;
					collider.offset = MirrorVector(ctx, ReadVec3(FindArray(*capsule, "offset"), { 0.0f, 0.0f, 0.0f }));
					collider.tail = MirrorVector(ctx, ReadVec3(FindArray(*capsule, "tail"), { 0.0f, 0.0f, 0.0f }));
					collider.radius = GetFloat(*capsule, "radius", 0.0f);
				} else {
					continue;
				}
				colliderIndex.back() = static_cast<int32_t>(out.colliders.size());
				out.colliders.push_back(collider);
			}
		}
		// 当たり判定のまとまり（番号の並び）
		std::vector<std::vector<int32_t>> groups;
		if (const JsonValue* colliderGroups = FindArray(spring, "colliderGroups")) {
			for (size_t i = 0; i < colliderGroups->Size(); ++i) {
				groups.emplace_back();
				const JsonValue& group = colliderGroups->At(i);
				const JsonValue* members = group.IsObject() ? FindArray(group, "colliders") : nullptr;
				for (size_t m = 0; members != nullptr && m < members->Size(); ++m) {
					const int32_t index = static_cast<int32_t>(members->At(m).AsNumber(-1.0));
					if (index >= 0 && static_cast<size_t>(index) < colliderIndex.size() && colliderIndex[static_cast<size_t>(index)] >= 0) {
						groups.back().push_back(colliderIndex[static_cast<size_t>(index)]);
					}
				}
			}
		}
		// 揺れる骨の列（joints の最後は、先の位置だけを決める骨）
		if (const JsonValue* springs = FindArray(spring, "springs")) {
			for (size_t i = 0; i < springs->Size(); ++i) {
				const JsonValue& item = springs->At(i);
				const JsonValue* joints = item.IsObject() ? FindArray(item, "joints") : nullptr;
				if (joints == nullptr || joints->Size() == 0) {
					continue;
				}
				SpringChain chain;
				chain.name = GetString(item, "name");
				const int32_t center = GetInt(item, "center", -1);
				chain.center = validNode(center) ? center : -1;
				std::vector<SpringJoint> all;
				for (size_t j = 0; j < joints->Size(); ++j) {
					const JsonValue& entry = joints->At(j);
					if (!entry.IsObject() || !validNode(GetInt(entry, "node", -1))) {
						continue;
					}
					SpringJoint joint;
					joint.node = GetInt(entry, "node", -1);
					joint.hitRadius = GetFloat(entry, "hitRadius", 0.0f);
					joint.stiffness = GetFloat(entry, "stiffness", 1.0f);
					joint.gravityPower = GetFloat(entry, "gravityPower", 0.0f);
					joint.gravityDir = MirrorVector(ctx, ReadVec3(FindArray(entry, "gravityDir"), { 0.0f, -1.0f, 0.0f }));
					joint.dragForce = GetFloat(entry, "dragForce", 0.5f);
					all.push_back(joint);
				}
				if (all.empty()) {
					continue;
				}
				if (all.size() >= 2) {
					chain.tailNode = all.back().node;
					all.pop_back();
				}
				chain.joints = std::move(all);
				if (const JsonValue* useGroups = FindArray(item, "colliderGroups")) {
					for (size_t g = 0; g < useGroups->Size(); ++g) {
						const int32_t group = static_cast<int32_t>(useGroups->At(g).AsNumber(-1.0));
						if (group >= 0 && static_cast<size_t>(group) < groups.size()) {
							for (int32_t collider : groups[static_cast<size_t>(group)]) {
								if (std::find(chain.colliders.begin(), chain.colliders.end(), collider) == chain.colliders.end()) {
									chain.colliders.push_back(collider);
								}
							}
						}
					}
				}
				out.chains.push_back(std::move(chain));
			}
		}
	}

	// VRM 0.x: VRM.secondaryAnimation（boneGroups・colliderGroups）。
	// 値は Unity の座標（glTF とは Z が逆）なので、Z を反転してから、このエンジンの座標に直す
	void LoadSpringBonesVrm0(Context& ctx, const JsonValue& secondary) {
		SpringBoneData& out = ctx.out.springBones;
		const int32_t nodeCount = static_cast<int32_t>(ctx.out.nodes.size());
		auto validNode = [&](int32_t node) { return node >= 0 && node < nodeCount; };
		auto fromUnity = [&](const Vector3& v) { return MirrorVector(ctx, { v.x, v.y, -v.z }); };

		// 当たり判定のまとまり（1 つのノードに、球がいくつか）
		std::vector<std::vector<int32_t>> groups;
		if (const JsonValue* colliderGroups = FindArray(secondary, "colliderGroups")) {
			for (size_t i = 0; i < colliderGroups->Size(); ++i) {
				groups.emplace_back();
				const JsonValue& group = colliderGroups->At(i);
				const int32_t node = group.IsObject() ? GetInt(group, "node", -1) : -1;
				const JsonValue* colliders = group.IsObject() ? FindArray(group, "colliders") : nullptr;
				for (size_t c = 0; validNode(node) && colliders != nullptr && c < colliders->Size(); ++c) {
					const JsonValue& item = colliders->At(c);
					if (!item.IsObject()) {
						continue;
					}
					SpringCollider collider;
					collider.node = node;
					collider.offset = fromUnity(ReadXyz(item.Find("offset"), { 0.0f, 0.0f, 0.0f }));
					collider.radius = GetFloat(item, "radius", 0.0f);
					groups.back().push_back(static_cast<int32_t>(out.colliders.size()));
					out.colliders.push_back(collider);
				}
			}
		}

		const JsonValue* boneGroups = FindArray(secondary, "boneGroups");
		for (size_t i = 0; boneGroups != nullptr && i < boneGroups->Size(); ++i) {
			const JsonValue& item = boneGroups->At(i);
			if (!item.IsObject()) {
				continue;
			}
			SpringJoint params;
			params.stiffness = GetFloat(item, "stiffiness", GetFloat(item, "stiffness", 1.0f)); // VRM 0.x の名前は "stiffiness"（つづりが違う）
			params.gravityPower = GetFloat(item, "gravityPower", 0.0f);
			params.gravityDir = fromUnity(ReadXyz(item.Find("gravityDir"), { 0.0f, -1.0f, 0.0f }));
			params.dragForce = GetFloat(item, "dragForce", 0.4f);
			params.hitRadius = GetFloat(item, "hitRadius", 0.02f);
			const int32_t center = GetInt(item, "center", -1);
			std::vector<int32_t> colliders;
			if (const JsonValue* useGroups = FindArray(item, "colliderGroups")) {
				for (size_t g = 0; g < useGroups->Size(); ++g) {
					const int32_t group = static_cast<int32_t>(useGroups->At(g).AsNumber(-1.0));
					if (group >= 0 && static_cast<size_t>(group) < groups.size()) {
						colliders.insert(colliders.end(), groups[static_cast<size_t>(group)].begin(), groups[static_cast<size_t>(group)].end());
					}
				}
			}
			// 根元の骨から下の骨すべてが揺れる。1 本目の子へ向かって列にし、ほかの子からは、別の列を始める。
			// 子のない骨は、骨の向きに 7cm 先を、骨の先にする
			std::vector<int32_t> starts;
			if (const JsonValue* bones = FindArray(item, "bones")) {
				for (size_t b = 0; b < bones->Size(); ++b) {
					const int32_t node = static_cast<int32_t>(bones->At(b).AsNumber(-1.0));
					if (validNode(node)) {
						starts.push_back(node);
					}
				}
			}
			for (size_t s = 0; s < starts.size(); ++s) { // 列を作る途中で、starts に足していく
				SpringChain chain;
				chain.name = GetString(item, "comment");
				chain.center = validNode(center) ? center : -1;
				chain.colliders = colliders;
				int32_t node = starts[s];
				while (node >= 0) {
					SpringJoint joint = params;
					joint.node = node;
					chain.joints.push_back(joint);
					const std::vector<int32_t>& children = ctx.out.nodes[static_cast<size_t>(node)].children;
					for (size_t c = 1; c < children.size(); ++c) {
						starts.push_back(children[c]);
					}
					node = children.empty() ? -1 : children.front();
				}
				out.chains.push_back(std::move(chain));
			}
		}
	}

	void LoadSpringBones(Context& ctx) {
		const JsonValue* extensions = FindObject(ctx.root, "extensions");
		if (extensions == nullptr) {
			return;
		}
		if (const JsonValue* spring = FindObject(*extensions, "VRMC_springBone")) {
			LoadSpringBonesVrm1(ctx, *spring);
			return;
		}
		const JsonValue* vrm0 = FindObject(*extensions, "VRM");
		if (const JsonValue* secondary = vrm0 != nullptr ? FindObject(*vrm0, "secondaryAnimation") : nullptr) {
			LoadSpringBonesVrm0(ctx, *secondary);
		}
	}

	// primitive の三角形の頂点番号を、三角形リストの形にする
	bool BuildTriangleIndices(int32_t mode, const std::vector<uint32_t>& source, std::vector<uint32_t>& out) {
		out.clear();
		if (mode == kModeTriangles) {
			out.assign(source.begin(), source.begin() + static_cast<std::ptrdiff_t>(source.size() / 3 * 3));
		} else if (mode == kModeTriangleStrip) {
			for (size_t i = 0; i + 2 < source.size(); ++i) {
				// 1 つおきに、回り順を入れ替えて、すべて同じ向きにする（glTF の決まりの並び）
				if (i % 2 == 0) {
					out.insert(out.end(), { source[i], source[i + 1], source[i + 2] });
				} else {
					out.insert(out.end(), { source[i], source[i + 2], source[i + 1] });
				}
			}
		} else if (mode == kModeTriangleFan) {
			for (size_t i = 1; i + 1 < source.size(); ++i) {
				out.insert(out.end(), { source[0], source[i], source[i + 1] });
			}
		} else {
			return false;
		}
		return true;
	}

	bool LoadPrimitive(Context& ctx, int32_t nodeIndex, const std::string& meshName, const JsonValue& primitive, size_t primitiveNumber) {
		const GltfNode& node = ctx.out.nodes[static_cast<size_t>(nodeIndex)];
		const std::string label = "メッシュ \"" + meshName + "\" の " + std::to_string(primitiveNumber + 1) + " つめ";
		const JsonValue* attributes = FindObject(primitive, "attributes");
		if (attributes == nullptr) {
			ctx.out.warnings.push_back(label + " に attributes がないので、とばしました");
			return true;
		}
		const int32_t mode = GetInt(primitive, "mode", kModeTriangles);
		if (mode != kModeTriangles && mode != kModeTriangleStrip && mode != kModeTriangleFan) {
			ctx.out.warnings.push_back(label + " は三角形ではない（線・点）ので、とばしました");
			return true;
		}
		if (const JsonValue* extensions = FindObject(primitive, "extensions")) {
			if (extensions->Find("KHR_draco_mesh_compression") != nullptr) {
				return ctx.Fail(label + " は Draco で圧縮されています（圧縮なしで書き出してください）");
			}
		}

		const int32_t positionAccessor = GetInt(*attributes, "POSITION", -1);
		if (positionAccessor < 0) {
			ctx.out.warnings.push_back(label + " に頂点の位置がないので、とばしました");
			return true;
		}
		std::vector<float> positions;
		int32_t positionComponents = 0;
		if (!ReadAccessor(ctx, positionAccessor, positions, positionComponents)) {
			return false;
		}
		if (positionComponents != 3) {
			return ctx.Fail(label + " の頂点の位置が VEC3 ではありません");
		}
		const size_t vertexCount = positions.size() / 3;

		// 頂点ごとの、ほかの値（なければ空のまま）
		auto readOptional = [&](std::string_view name, int32_t expected, std::vector<float>& values) -> bool {
			const int32_t accessor = GetInt(*attributes, name, -1);
			if (accessor < 0) {
				values.clear();
				return true;
			}
			int32_t components = 0;
			if (!ReadAccessor(ctx, accessor, values, components)) {
				return false;
			}
			if (components < expected || values.size() / static_cast<size_t>(components) != vertexCount) {
				ctx.out.warnings.push_back(label + " の " + std::string(name) + " の数が合わないので、使いませんでした");
				values.clear();
				return true;
			}
			if (components != expected) {
				// 余分な成分（法線の VEC4 など）を落とす
				std::vector<float> trimmed;
				trimmed.reserve(vertexCount * static_cast<size_t>(expected));
				for (size_t v = 0; v < vertexCount; ++v) {
					for (int32_t c = 0; c < expected; ++c) {
						trimmed.push_back(values[v * static_cast<size_t>(components) + static_cast<size_t>(c)]);
					}
				}
				values = std::move(trimmed);
			}
			return true;
		};
		std::vector<float> normals;
		std::vector<float> texcoords;
		std::vector<float> joints;
		std::vector<float> weights;
		if (!readOptional("NORMAL", 3, normals) || !readOptional("TEXCOORD_0", 2, texcoords)) {
			return false;
		}
		const bool skinned = node.skin >= 0 && static_cast<size_t>(node.skin) < ctx.out.skins.size()
			&& attributes->Find("JOINTS_0") != nullptr && attributes->Find("WEIGHTS_0") != nullptr;
		if (skinned) {
			if (!readOptional("JOINTS_0", 4, joints) || !readOptional("WEIGHTS_0", 4, weights)) {
				return false;
			}
		}
		const bool hasSkinData = skinned && !joints.empty() && !weights.empty();

		// 頂点の番号（なければ、頂点を並びの順に使う）
		std::vector<uint32_t> sourceIndices;
		const int32_t indexAccessor = GetInt(primitive, "indices", -1);
		if (indexAccessor >= 0) {
			int32_t components = 0;
			if (!ReadAccessor(ctx, indexAccessor, sourceIndices, components)) {
				return false;
			}
			for (uint32_t index : sourceIndices) {
				if (index >= vertexCount) {
					return ctx.Fail(label + " の頂点の番号が、範囲の外です");
				}
			}
		} else {
			sourceIndices.resize(vertexCount);
			for (size_t v = 0; v < vertexCount; ++v) {
				sourceIndices[v] = static_cast<uint32_t>(v);
			}
		}

		GltfPrimitive result;
		result.name = meshName;
		result.node = nodeIndex;
		result.material = GetInt(primitive, "material", -1);
		if (result.material >= static_cast<int32_t>(ctx.out.materials.size())) {
			ctx.out.warnings.push_back(label + " のマテリアルが見つからないので、白で描きます");
			result.material = -1;
		}
		BuildTriangleIndices(mode, sourceIndices, result.mesh.indices);

		// スキンなしのメッシュは、ノードの変換を頂点に反映する（スキンありは、glTF の決まりでノードの変換を使わない）
		const Matrix4x4 world = hasSkinData ? MakeIdentity4x4() : node.worldMatrix;
		const Matrix4x4 normalMatrix = Transpose(Inverse(world));

		// 鏡に映すと、三角形の回り順が逆になるので、元に戻す（ノードの変換が裏返しなら、もう一度逆にする）
		const bool flip = !(Determinant3x3(world) < 0.0f);
		if (flip) {
			for (size_t t = 0; t + 2 < result.mesh.indices.size(); t += 3) {
				std::swap(result.mesh.indices[t + 1], result.mesh.indices[t + 2]);
			}
		}

		result.mesh.vertices.resize(vertexCount);
		for (size_t v = 0; v < vertexCount; ++v) {
			VertexData& vertex = result.mesh.vertices[v];
			const Vector3 position = Transform(MirrorVector(ctx, { positions[v * 3], positions[v * 3 + 1], positions[v * 3 + 2] }), world);
			vertex.position = { position.x, position.y, position.z, 1.0f };
			vertex.texcoord = texcoords.empty() ? Vector2{ 0.0f, 0.0f } : Vector2{ texcoords[v * 2], texcoords[v * 2 + 1] };
			if (!normals.empty()) {
				const Vector3 normal = TransformNormal(MirrorVector(ctx, { normals[v * 3], normals[v * 3 + 1], normals[v * 3 + 2] }), normalMatrix);
				vertex.normal = NormalizeOr(normal, { 0.0f, 1.0f, 0.0f });
			} else {
				vertex.normal = { 0.0f, 0.0f, 0.0f };
			}
		}

		// 法線がなければ、面の向きから求める（周りの面の向きを足して、なめらかにする）
		if (normals.empty()) {
			for (size_t t = 0; t + 2 < result.mesh.indices.size(); t += 3) {
				VertexData& a = result.mesh.vertices[result.mesh.indices[t]];
				VertexData& b = result.mesh.vertices[result.mesh.indices[t + 1]];
				VertexData& c = result.mesh.vertices[result.mesh.indices[t + 2]];
				const Vector3 e1 = { b.position.x - a.position.x, b.position.y - a.position.y, b.position.z - a.position.z };
				const Vector3 e2 = { c.position.x - a.position.x, c.position.y - a.position.y, c.position.z - a.position.z };
				const Vector3 faceNormal = {
					e1.y * e2.z - e1.z * e2.y,
					e1.z * e2.x - e1.x * e2.z,
					e1.x * e2.y - e1.y * e2.x,
				};
				for (VertexData* vertex : { &a, &b, &c }) {
					vertex->normal = { vertex->normal.x + faceNormal.x, vertex->normal.y + faceNormal.y, vertex->normal.z + faceNormal.z };
				}
			}
			for (VertexData& vertex : result.mesh.vertices) {
				vertex.normal = NormalizeOr(vertex.normal, { 0.0f, 1.0f, 0.0f });
			}
		}

		// 表情の形（モーフターゲット）: 頂点ごとの、位置と法線の差（頂点と同じ向きに直す）
		if (const JsonValue* targets = FindArray(primitive, "targets")) {
			for (size_t t = 0; t < targets->Size(); ++t) {
				GltfMorphTarget target;
				const JsonValue& item = targets->At(t);
				if (item.IsObject()) {
					std::vector<float> values;
					int32_t components = 0;
					const int32_t positionTarget = GetInt(item, "POSITION", -1);
					if (positionTarget >= 0 && ReadAccessor(ctx, positionTarget, values, components) && components == 3 && values.size() == vertexCount * 3) {
						target.positions.resize(vertexCount);
						for (size_t v = 0; v < vertexCount; ++v) {
							target.positions[v] = TransformNormal(MirrorVector(ctx, { values[v * 3], values[v * 3 + 1], values[v * 3 + 2] }), world);
						}
					}
					const int32_t normalTarget = GetInt(item, "NORMAL", -1);
					if (normalTarget >= 0 && ReadAccessor(ctx, normalTarget, values, components) && components == 3 && values.size() == vertexCount * 3) {
						target.normals.resize(vertexCount);
						for (size_t v = 0; v < vertexCount; ++v) {
							target.normals[v] = TransformNormal(MirrorVector(ctx, { values[v * 3], values[v * 3 + 1], values[v * 3 + 2] }), normalMatrix);
						}
					}
				}
				result.morphTargets.push_back(std::move(target)); // 読めなかったものも、番号を合わせるために空で入れる
			}
			ctx.error.clear(); // 読めなかった表情の形は、とばす（モデルは読む）
		}
		result.meshIndex = node.mesh;

		// 骨の番号と重み（あとでスキニングに使う）
		if (hasSkinData) {
			result.skin = node.skin;
			const size_t jointCount = ctx.out.skins[static_cast<size_t>(node.skin)].joints.size();
			result.joints.resize(vertexCount);
			result.weights.resize(vertexCount);
			for (size_t v = 0; v < vertexCount; ++v) {
				float weight[4] = {};
				float sum = 0.0f;
				for (size_t c = 0; c < 4; ++c) {
					const float joint = joints[v * 4 + c];
					const bool validJoint = joint >= 0.0f && static_cast<size_t>(joint) < jointCount;
					result.joints[v][c] = validJoint ? static_cast<uint16_t>(joint) : uint16_t{ 0 };
					weight[c] = validJoint ? (std::max)(weights[v * 4 + c], 0.0f) : 0.0f;
					sum += weight[c];
				}
				if (sum > 0.0f) {
					result.weights[v] = { weight[0] / sum, weight[1] / sum, weight[2] / sum, weight[3] / sum };
				} else {
					result.weights[v] = { 1.0f, 0.0f, 0.0f, 0.0f };
				}
			}
		}

		ctx.out.primitives.push_back(std::move(result));
		return true;
	}

	bool LoadMeshes(Context& ctx) {
		const JsonValue* meshes = FindArray(ctx.root, "meshes");
		if (meshes == nullptr) {
			return true;
		}

		// 描くノード（シーンに入っているノードと、その子。シーンが書かれていなければ、すべて）
		const size_t nodeCount = ctx.out.nodes.size();
		std::vector<uint8_t> drawn(nodeCount, 0);
		const JsonValue* scene = ctx.Item("scenes", GetInt(ctx.root, "scene", 0));
		const JsonValue* sceneNodes = scene != nullptr ? FindArray(*scene, "nodes") : nullptr;
		if (sceneNodes == nullptr) {
			std::fill(drawn.begin(), drawn.end(), static_cast<uint8_t>(1));
		} else {
			std::vector<int32_t> stack;
			for (size_t i = 0; i < sceneNodes->Size(); ++i) {
				const int32_t index = static_cast<int32_t>(sceneNodes->At(i).AsNumber(-1.0));
				if (index >= 0 && static_cast<size_t>(index) < nodeCount) {
					stack.push_back(index);
				}
			}
			while (!stack.empty()) {
				const int32_t index = stack.back();
				stack.pop_back();
				if (drawn[static_cast<size_t>(index)] != 0) {
					continue;
				}
				drawn[static_cast<size_t>(index)] = 1;
				for (int32_t child : ctx.out.nodes[static_cast<size_t>(index)].children) {
					stack.push_back(child);
				}
			}
		}

		for (size_t n = 0; n < nodeCount; ++n) {
			const int32_t meshIndex = ctx.out.nodes[n].mesh;
			if (meshIndex < 0 || drawn[n] == 0) {
				continue;
			}
			const JsonValue* mesh = ctx.Item("meshes", meshIndex);
			if (mesh == nullptr) {
				return ctx.Fail("node " + std::to_string(n) + " のメッシュがありません");
			}
			std::string meshName = GetString(*mesh, "name");
			if (meshName.empty()) {
				meshName = ctx.out.nodes[n].name.empty() ? "mesh" + std::to_string(meshIndex) : ctx.out.nodes[n].name;
			}
			const JsonValue* primitives = FindArray(*mesh, "primitives");
			if (primitives == nullptr) {
				continue;
			}
			for (size_t p = 0; p < primitives->Size(); ++p) {
				if (primitives->At(p).IsObject() && !LoadPrimitive(ctx, static_cast<int32_t>(n), meshName, primitives->At(p), p)) {
					return false;
				}
			}
		}
		return true;
	}

	bool ParseDocument(std::string_view jsonText, const std::vector<uint8_t>* glbBin, const std::string& directoryPath, GltfModelData& out, std::string& error) {
		// UTF-8 の BOM があれば外す
		if (jsonText.size() >= 3 && static_cast<uint8_t>(jsonText[0]) == 0xEF && static_cast<uint8_t>(jsonText[1]) == 0xBB && static_cast<uint8_t>(jsonText[2]) == 0xBF) {
			jsonText.remove_prefix(3);
		}
		JsonParseResult parsed = ParseJson(jsonText);
		if (!parsed.ok || !parsed.value.IsObject()) {
			error = "glTF の JSON を読めません: " + parsed.error;
			return false;
		}
		const JsonValue& root = parsed.value;

		// 必須の拡張機能のうち、このエンジンが読めないもの
		if (const JsonValue* required = FindArray(root, "extensionsRequired")) {
			for (size_t i = 0; i < required->Size(); ++i) {
				const std::string name = required->At(i).AsString();
				if (name != "KHR_materials_unlit" && name != "KHR_mesh_quantization" && name != "KHR_texture_transform") {
					error = "この glTF は、対応していない拡張機能が必要です: " + name;
					return false;
				}
			}
		}

		out = GltfModelData{};
		Context ctx(root, directoryPath, out);

		// VRM かどうか（VRM 0.x は正面が -Z なので、X を反転して、正面を -Z = 初期のカメラの方に向ける）
		const JsonValue* extensions = FindObject(root, "extensions");
		if (extensions != nullptr && extensions->Find("VRMC_vrm") != nullptr) {
			out.vrmVersion = 2;
		} else if ((extensions != nullptr && extensions->Find("VRM") != nullptr) || ArrayContains(FindArray(root, "extensionsUsed"), "VRM")) {
			out.vrmVersion = 1;
			ctx.mirrorX = -1.0f;
			ctx.mirrorZ = 1.0f;
		}

		const bool ok = LoadBuffers(ctx, glbBin) && LoadImages(ctx) && LoadNodes(ctx) && LoadSkins(ctx);
		if (ok) {
			LoadMaterials(ctx);
			LoadHumanBones(ctx);
			LoadSpringBones(ctx);
			LoadExpressions(ctx);
		}
		if (!ok || !LoadMeshes(ctx) || !LoadAnimations(ctx)) {
			error = ctx.error;
			return false;
		}
		if (out.primitives.empty() && out.animations.empty()) {
			error = "描けるメッシュがありません";
			return false;
		}
		return true;
	}

	uint32_t ReadU32(const uint8_t* p) {
		return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
	}

} // namespace

size_t GltfModelData::GetTriangleCount() const {
	size_t count = 0;
	for (const GltfPrimitive& primitive : primitives) {
		count += primitive.mesh.indices.size() / 3;
	}
	return count;
}

std::vector<Matrix4x4> GetRestPoseWorlds(const GltfModelData& data) {
	std::vector<Matrix4x4> worlds;
	worlds.reserve(data.nodes.size());
	for (const GltfNode& node : data.nodes) {
		worlds.push_back(node.worldMatrix);
	}
	return worlds;
}

void SkinPrimitive(const GltfModelData& data, const GltfPrimitive& primitive, const std::vector<Matrix4x4>& nodeWorlds, std::vector<VertexData>& out) {
	out = primitive.mesh.vertices;
	if (primitive.skin < 0 || static_cast<size_t>(primitive.skin) >= data.skins.size() ||
		primitive.joints.size() != out.size() || primitive.weights.size() != out.size()) {
		return;
	}

	// 骨ごとの行列（バインドポーズの逆行列 × 今の骨のワールド行列）
	const GltfSkin& skin = data.skins[static_cast<size_t>(primitive.skin)];
	std::vector<Matrix4x4> jointMatrices(skin.joints.size(), MakeIdentity4x4());
	for (size_t j = 0; j < skin.joints.size(); ++j) {
		const size_t node = static_cast<size_t>(skin.joints[j]);
		if (node < nodeWorlds.size()) {
			jointMatrices[j] = Multiply(skin.inverseBindMatrices[j], nodeWorlds[node]);
		}
	}

	for (size_t v = 0; v < out.size(); ++v) {
		const VertexData& source = primitive.mesh.vertices[v];
		const float weight[4] = { primitive.weights[v].x, primitive.weights[v].y, primitive.weights[v].z, primitive.weights[v].w };
		Vector3 position = { 0.0f, 0.0f, 0.0f };
		Vector3 normal = { 0.0f, 0.0f, 0.0f };
		const Vector3 sourcePosition = { source.position.x, source.position.y, source.position.z };
		for (size_t c = 0; c < 4; ++c) {
			if (weight[c] <= 0.0f) {
				continue;
			}
			const Matrix4x4& m = jointMatrices[primitive.joints[v][c]];
			const Vector3 p = Transform(sourcePosition, m);
			const Vector3 n = TransformNormal(source.normal, m);
			position = { position.x + p.x * weight[c], position.y + p.y * weight[c], position.z + p.z * weight[c] };
			normal = { normal.x + n.x * weight[c], normal.y + n.y * weight[c], normal.z + n.z * weight[c] };
		}
		out[v].position = { position.x, position.y, position.z, 1.0f };
		out[v].normal = NormalizeOr(normal, source.normal);
	}
}

bool DecodeBase64(const std::string& text, std::vector<uint8_t>& out) {
	out.clear();
	out.reserve(text.size() / 4 * 3);
	uint32_t accumulator = 0;
	int32_t bits = 0;
	bool padding = false;
	for (char c : text) {
		int32_t value = -1;
		if (c >= 'A' && c <= 'Z') {
			value = c - 'A';
		} else if (c >= 'a' && c <= 'z') {
			value = c - 'a' + 26;
		} else if (c >= '0' && c <= '9') {
			value = c - '0' + 52;
		} else if (c == '+' || c == '-') {
			value = 62;
		} else if (c == '/' || c == '_') {
			value = 63;
		} else if (c == '=') {
			padding = true;
			continue;
		} else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
			continue;
		} else {
			return false;
		}
		if (padding) {
			return false; // '=' のあとに文字がある
		}
		accumulator = (accumulator << 6) | static_cast<uint32_t>(value);
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out.push_back(static_cast<uint8_t>((accumulator >> bits) & 0xFF));
		}
	}
	return true;
}

bool IsGltfExtension(const std::string& lowerExtension) {
	return lowerExtension == ".gltf" || lowerExtension == ".glb" || lowerExtension == ".vrm";
}

bool ParseGltf(const uint8_t* data, size_t size, const std::string& directoryPath, GltfModelData& out, std::string& error) {
	if (data == nullptr || size == 0) {
		error = "ファイルが空です";
		return false;
	}

	// GLB（バイナリ）: 12 バイトのヘッダーと、JSON・BIN のチャンク
	if (size >= 12 && ReadU32(data) == kGlbMagic) {
		const uint32_t version = ReadU32(data + 4);
		const size_t length = (std::min)(static_cast<size_t>(ReadU32(data + 8)), size);
		if (version != 2) {
			error = "GLB のバージョン " + std::to_string(version) + " には対応していません（2 だけ）";
			return false;
		}
		std::string_view jsonText;
		std::vector<uint8_t> bin;
		bool hasJson = false;
		bool hasBin = false;
		size_t offset = 12;
		while (offset + 8 <= length) {
			const size_t chunkLength = ReadU32(data + offset);
			const uint32_t chunkType = ReadU32(data + offset + 4);
			offset += 8;
			if (chunkLength > length - offset) {
				error = "GLB のチャンクが、ファイルの外まで続いています";
				return false;
			}
			if (chunkType == kGlbChunkJson && !hasJson) {
				jsonText = std::string_view(reinterpret_cast<const char*>(data + offset), chunkLength);
				hasJson = true;
			} else if (chunkType == kGlbChunkBin && !hasBin) {
				bin.assign(data + offset, data + offset + chunkLength);
				hasBin = true;
			}
			offset += chunkLength;
		}
		if (!hasJson) {
			error = "GLB に JSON のチャンクがありません";
			return false;
		}
		return ParseDocument(jsonText, hasBin ? &bin : nullptr, directoryPath, out, error);
	}

	// .gltf（JSON のテキスト）
	return ParseDocument(std::string_view(reinterpret_cast<const char*>(data), size), nullptr, directoryPath, out, error);
}

bool LoadGltfFile(const std::string& filePath, GltfModelData& out, std::string& error) {
	std::vector<uint8_t> bytes;
	if (!ReadFileBytes(filePath, bytes)) {
		error = "ファイルを開けません: " + filePath;
		return false;
	}
	return ParseGltf(bytes.data(), bytes.size(), DirectoryOf(filePath), out, error);
}

} // namespace Engine
