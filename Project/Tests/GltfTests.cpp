#include "TestFramework.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "Asset/GltfLoader.h"

using namespace Engine;

// glTF の読み込み（座標の直し方・GLB・スキン・マテリアル・壊れたファイル）のテスト。GPU は使わない

namespace {

// テスト用のバッファを作る
class BufferBuilder {
public:
	size_t AddFloats(const std::vector<float>& values) {
		return AddBytes(values.data(), values.size() * sizeof(float));
	}
	size_t AddU16(const std::vector<uint16_t>& values) {
		return AddBytes(values.data(), values.size() * sizeof(uint16_t));
	}
	size_t AddBytes(const void* data, size_t size) {
		const size_t offset = bytes_.size();
		const uint8_t* p = static_cast<const uint8_t*>(data);
		bytes_.insert(bytes_.end(), p, p + size);
		while (bytes_.size() % 4 != 0) {
			bytes_.push_back(0); // 4 バイト境界に揃える
		}
		return offset;
	}
	const std::vector<uint8_t>& Bytes() const { return bytes_; }

private:
	std::vector<uint8_t> bytes_;
};

std::string EncodeBase64(const std::vector<uint8_t>& data) {
	static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string result;
	for (size_t i = 0; i < data.size(); i += 3) {
		const uint32_t b0 = data[i];
		const uint32_t b1 = i + 1 < data.size() ? data[i + 1] : 0u;
		const uint32_t b2 = i + 2 < data.size() ? data[i + 2] : 0u;
		const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
		result.push_back(kTable[(triple >> 18) & 63]);
		result.push_back(kTable[(triple >> 12) & 63]);
		result.push_back(i + 1 < data.size() ? kTable[(triple >> 6) & 63] : '=');
		result.push_back(i + 2 < data.size() ? kTable[triple & 63] : '=');
	}
	return result;
}

// 三角形 1 枚（位置 3 つと、頂点の番号）のバッファと、その bufferViews・accessors の JSON
struct TriangleParts {
	BufferBuilder buffer;
	std::string bufferViews;
	std::string accessors;
};

TriangleParts MakeTriangle() {
	TriangleParts parts;
	const size_t positions = parts.buffer.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0 });
	const size_t indices = parts.buffer.AddU16({ 0, 1, 2 });
	parts.bufferViews =
		"{\"buffer\":0,\"byteOffset\":" + std::to_string(positions) + ",\"byteLength\":36},"
		"{\"buffer\":0,\"byteOffset\":" + std::to_string(indices) + ",\"byteLength\":6}";
	parts.accessors =
		"{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"},"
		"{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}";
	return parts;
}

bool ParseText(const std::string& json, GltfModelData& out, std::string& error) {
	return ParseGltf(reinterpret_cast<const uint8_t*>(json.data()), json.size(), "", out, error);
}

// JSON と BIN を GLB の形にまとめる
std::vector<uint8_t> MakeGlb(std::string json, const std::vector<uint8_t>& bin) {
	while (json.size() % 4 != 0) {
		json.push_back(' ');
	}
	std::vector<uint8_t> glb;
	auto pushU32 = [&glb](uint32_t value) {
		for (int i = 0; i < 4; ++i) {
			glb.push_back(static_cast<uint8_t>((value >> (8 * i)) & 0xFF));
		}
	};
	const uint32_t total = static_cast<uint32_t>(12 + 8 + json.size() + 8 + bin.size());
	pushU32(0x46546C67);
	pushU32(2);
	pushU32(total);
	pushU32(static_cast<uint32_t>(json.size()));
	pushU32(0x4E4F534A);
	glb.insert(glb.end(), json.begin(), json.end());
	pushU32(static_cast<uint32_t>(bin.size()));
	pushU32(0x004E4942);
	glb.insert(glb.end(), bin.begin(), bin.end());
	return glb;
}

} // namespace

TEST_CASE(Gltf_Base64) {
	std::vector<uint8_t> bytes;
	CHECK(DecodeBase64("SGVsbG8=", bytes));
	CHECK(std::string(bytes.begin(), bytes.end()) == "Hello");
	CHECK(DecodeBase64("SGVs\nbG8h", bytes));
	CHECK(std::string(bytes.begin(), bytes.end()) == "Hello!");
	CHECK(!DecodeBase64("SGV*", bytes));
	CHECK(IsGltfExtension(".vrm") && IsGltfExtension(".glb") && IsGltfExtension(".gltf") && !IsGltfExtension(".obj"));
}

TEST_CASE(Gltf_TriangleIsConvertedToLeftHanded) {
	TriangleParts parts = MakeTriangle();
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) +
		",\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(parts.buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + "],\"accessors\":[" + parts.accessors + "],"
		"\"meshes\":[{\"name\":\"Tri\",\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
		"\"nodes\":[{\"mesh\":0,\"translation\":[0,0,2]}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0}";
	GltfModelData data;
	std::string error;
	CHECK(ParseText(json, data, error));
	CHECK(error.empty());
	CHECK(data.vrmVersion == 0);
	CHECK(data.primitives.size() == 1);
	if (data.primitives.size() != 1) {
		return;
	}
	const GltfPrimitive& primitive = data.primitives[0];
	CHECK(primitive.name == "Tri");
	CHECK(primitive.material == -1);
	CHECK(primitive.mesh.vertices.size() == 3);
	CHECK(primitive.mesh.indices.size() == 3);
	CHECK(data.GetTriangleCount() == 1);
	// Z を反転（+Z が正面 → -Z が正面）し、ノードの位置（Z = 2）も反映される
	CHECK_NEAR(primitive.mesh.vertices[1].position.x, 1.0f, 1e-6f);
	CHECK_NEAR(primitive.mesh.vertices[0].position.z, -2.0f, 1e-6f);
	CHECK_NEAR(primitive.mesh.vertices[2].position.y, 1.0f, 1e-6f);
	// 鏡に映したので、回り順を逆にする
	CHECK(primitive.mesh.indices[0] == 0 && primitive.mesh.indices[1] == 2 && primitive.mesh.indices[2] == 1);
	// 法線がないので、面から求める（glTF の +Z 向きの面 → このエンジンでは -Z 向き = カメラの方）
	CHECK_NEAR(primitive.mesh.vertices[0].normal.z, -1.0f, 1e-6f);
	CHECK_NEAR(primitive.mesh.vertices[0].normal.x, 0.0f, 1e-6f);
}

TEST_CASE(Gltf_GlbVrm0IsTurnedToFaceCamera) {
	TriangleParts parts = MakeTriangle();
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},\"extensionsUsed\":[\"VRM\"],\"extensions\":{\"VRM\":{}},"
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) + "}],"
		"\"bufferViews\":[" + parts.bufferViews + "],\"accessors\":[" + parts.accessors + "],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
		"\"nodes\":[{\"name\":\"Body\",\"mesh\":0,\"translation\":[0,0,2]}]}";
	const std::vector<uint8_t> glb = MakeGlb(json, parts.buffer.Bytes());
	GltfModelData data;
	std::string error;
	CHECK(ParseGltf(glb.data(), glb.size(), "", data, error));
	CHECK(data.vrmVersion == 1);
	CHECK(data.primitives.size() == 1);
	if (data.primitives.size() != 1) {
		return;
	}
	const GltfPrimitive& primitive = data.primitives[0];
	CHECK(primitive.name == "Body"); // メッシュに名前がなければ、ノードの名前
	// VRM 0.x は -Z が正面なので、X を反転する（Z はそのまま）
	CHECK_NEAR(primitive.mesh.vertices[1].position.x, -1.0f, 1e-6f);
	CHECK_NEAR(primitive.mesh.vertices[0].position.z, 2.0f, 1e-6f);
	CHECK(primitive.mesh.indices[1] == 2 && primitive.mesh.indices[2] == 1);
}

TEST_CASE(Gltf_NodeHierarchyAndNormals) {
	TriangleParts parts = MakeTriangle();
	const size_t normals = parts.buffer.AddFloats({ 0, 0, 1, 0, 0, 1, 0, 0, 1 });
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) +
		",\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(parts.buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + ",{\"buffer\":0,\"byteOffset\":" + std::to_string(normals) + ",\"byteLength\":36}],"
		"\"accessors\":[" + parts.accessors + ",{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":2},\"indices\":1}]}],"
		// 親は Y 軸まわりに +90 度（右手系）。子は X に 1 ずらした位置
		"\"nodes\":[{\"children\":[1],\"rotation\":[0,0.70710678,0,0.70710678]},{\"mesh\":0,\"translation\":[1,0,0]}]}";
	GltfModelData data;
	std::string error;
	CHECK(ParseText(json, data, error));
	CHECK(data.nodes.size() == 2);
	CHECK(data.primitives.size() == 1);
	if (data.primitives.size() != 1 || data.nodes.size() != 2) {
		return;
	}
	CHECK(data.nodes[1].parent == 0);
	CHECK(data.nodes[0].children.size() == 1);
	// glTF では (1,0,0) が (0,0,-1) へ回る → Z を反転して (0,0,1)
	const Vector4& origin = data.primitives[0].mesh.vertices[0].position;
	CHECK_NEAR(origin.x, 0.0f, 1e-5f);
	CHECK_NEAR(origin.z, 1.0f, 1e-5f);
	// 法線 +Z（glTF）も同じく回る: +Z → +X（glTF）→ Z の反転は X に影響しない
	const Vector3& normal = data.primitives[0].mesh.vertices[0].normal;
	CHECK_NEAR(normal.x, 1.0f, 1e-5f);
	CHECK_NEAR(normal.z, 0.0f, 1e-5f);
}

TEST_CASE(Gltf_SkinAndMaterial) {
	TriangleParts parts = MakeTriangle();
	const size_t joints = parts.buffer.AddU16({ 0, 1, 0, 0, 1, 0, 0, 0, 1, 1, 0, 0 });
	const size_t weights = parts.buffer.AddFloats({ 1, 1, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0 });
	const size_t ibm = parts.buffer.AddFloats({
		1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,
		1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 3, 1, // 平行移動 (0,-1,3)
	});
	const uint8_t png[] = { 0x89, 'P', 'N', 'G', 1, 2, 3 };
	const size_t image = parts.buffer.AddBytes(png, sizeof(png));
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) + "}],"
		"\"bufferViews\":[" + parts.bufferViews +
		",{\"buffer\":0,\"byteOffset\":" + std::to_string(joints) + ",\"byteLength\":24}"
		",{\"buffer\":0,\"byteOffset\":" + std::to_string(weights) + ",\"byteLength\":48}"
		",{\"buffer\":0,\"byteOffset\":" + std::to_string(ibm) + ",\"byteLength\":128}"
		",{\"buffer\":0,\"byteOffset\":" + std::to_string(image) + ",\"byteLength\":7}],"
		"\"accessors\":[" + parts.accessors +
		",{\"bufferView\":2,\"componentType\":5123,\"count\":3,\"type\":\"VEC4\"}"
		",{\"bufferView\":3,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"}"
		",{\"bufferView\":4,\"componentType\":5126,\"count\":2,\"type\":\"MAT4\"}],"
		"\"images\":[{\"bufferView\":5,\"mimeType\":\"image/png\"}],\"textures\":[{\"source\":0}],"
		"\"materials\":[{\"name\":\"Hair\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[1,0.5,0.25,1],\"baseColorTexture\":{\"index\":0},\"roughnessFactor\":0.25},"
		"\"alphaMode\":\"MASK\",\"alphaCutoff\":0.3,\"doubleSided\":true}],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"JOINTS_0\":2,\"WEIGHTS_0\":3},\"indices\":1,\"material\":0}]}],"
		"\"skins\":[{\"joints\":[1,2],\"inverseBindMatrices\":4}],"
		"\"nodes\":[{\"mesh\":0,\"skin\":0,\"translation\":[5,0,0]},{\"name\":\"Hips\",\"children\":[2]},{\"name\":\"Spine\",\"translation\":[0,1,0]}]}";
	const std::vector<uint8_t> glb = MakeGlb(json, parts.buffer.Bytes());
	GltfModelData data;
	std::string error;
	CHECK(ParseGltf(glb.data(), glb.size(), "", data, error));
	CHECK(data.primitives.size() == 1 && data.skins.size() == 1 && data.materials.size() == 1 && data.images.size() == 1);
	if (data.primitives.size() != 1 || data.skins.size() != 1 || data.materials.size() != 1 || data.images.size() != 1) {
		return;
	}

	// スキンありは、ノードの位置（X = 5）を頂点に反映しない
	const GltfPrimitive& primitive = data.primitives[0];
	CHECK_NEAR(primitive.mesh.vertices[1].position.x, 1.0f, 1e-6f);
	CHECK(primitive.skin == 0);
	CHECK(primitive.joints.size() == 3 && primitive.weights.size() == 3);
	CHECK(primitive.joints[0][0] == 0 && primitive.joints[0][1] == 1);
	CHECK_NEAR(primitive.weights[0].x, 0.5f, 1e-6f); // 重みの合計を 1 に直す
	CHECK_NEAR(primitive.weights[0].y, 0.5f, 1e-6f);
	CHECK_NEAR(primitive.weights[1].x, 1.0f, 1e-6f);
	CHECK_NEAR(primitive.weights[2].x, 1.0f, 1e-6f); // 重みがすべて 0 なら、最初の骨だけ

	// 読み込んだときの骨の姿勢で動かす: 骨 1 は (0,0,-3) ずらす行列になる（逆行列 (0,-1,-3) × 骨の位置 (0,1,0)）
	std::vector<VertexData> skinned;
	SkinPrimitive(data, primitive, GetRestPoseWorlds(data), skinned);
	CHECK(skinned.size() == 3);
	CHECK_NEAR(skinned[0].position.z, -1.5f, 1e-5f); // 半分ずつ
	CHECK_NEAR(skinned[1].position.x, 1.0f, 1e-5f);  // 骨 1 だけ
	CHECK_NEAR(skinned[1].position.z, -3.0f, 1e-5f);

	const GltfSkin& skin = data.skins[0];
	CHECK(skin.joints.size() == 2 && skin.joints[0] == 1 && skin.joints[1] == 2);
	CHECK(skin.inverseBindMatrices.size() == 2);
	CHECK_NEAR(skin.inverseBindMatrices[1].m[3][1], -1.0f, 1e-6f);
	CHECK_NEAR(skin.inverseBindMatrices[1].m[3][2], -3.0f, 1e-6f); // Z の反転
	CHECK(data.nodes[2].parent == 1);
	CHECK_NEAR(data.nodes[2].worldMatrix.m[3][1], 1.0f, 1e-6f);

	const GltfMaterial& material = data.materials[0];
	CHECK(material.name == "Hair");
	CHECK(material.alphaMode == GltfAlphaMode::kMask);
	CHECK_NEAR(material.alphaCutoff, 0.3f, 1e-6f);
	CHECK(material.doubleSided);
	CHECK_NEAR(material.baseColor.y, 0.5f, 1e-6f);
	CHECK_NEAR(material.roughness, 0.25f, 1e-6f);
	CHECK(material.baseColorImage == 0);
	CHECK(data.images[0].data.size() == 7 && data.images[0].data[1] == 'P');
	CHECK(data.images[0].filePath.empty());
	CHECK(data.images[0].mimeType == "image/png");
}

TEST_CASE(Gltf_TriangleStripAndExternalImage) {
	BufferBuilder buffer;
	buffer.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0 });
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":48,\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[{\"buffer\":0,\"byteLength\":48}],"
		"\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"}],"
		"\"images\":[{\"uri\":\"textures/My%20Skin.png\"}],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"mode\":5}]}],"
		"\"nodes\":[{\"mesh\":0}]}";
	GltfModelData data;
	std::string error;
	CHECK(ParseGltf(reinterpret_cast<const uint8_t*>(json.data()), json.size(), "Resource/Model", data, error));
	CHECK(data.primitives.size() == 1);
	if (data.primitives.size() != 1) {
		return;
	}
	// 4 頂点の帯 → 三角形 2 枚（回り順をそろえてから、鏡の分を逆にする）
	const std::vector<uint32_t>& indices = data.primitives[0].mesh.indices;
	CHECK(indices.size() == 6);
	CHECK(indices.size() == 6 && indices[0] == 0 && indices[1] == 2 && indices[2] == 1);
	CHECK(indices.size() == 6 && indices[3] == 1 && indices[4] == 2 && indices[5] == 3);
	CHECK(data.images.size() == 1 && data.images[0].filePath == "Resource/Model/textures/My Skin.png");
}

TEST_CASE(Gltf_MToonShadeOfVrm1AndVrm0) {
	TriangleParts parts = MakeTriangle();
	const std::string common =
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) +
		",\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(parts.buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + "],\"accessors\":[" + parts.accessors + "],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],\"nodes\":[{\"mesh\":0}],";

	// VRM 1.0: 光の当たり方 + shift を、-1+toony 〜 1-toony でつなぐ → 境目は 0 〜 0.4
	const std::string vrm1 = "{\"asset\":{\"version\":\"2.0\"},\"extensions\":{\"VRMC_vrm\":{}}," + common +
		"\"materials\":[{\"name\":\"Body\",\"extensions\":{\"VRMC_materials_mtoon\":{\"shadeColorFactor\":[1,0.6,0.5],"
		"\"shadingShiftFactor\":-0.2,\"shadingToonyFactor\":0.8,\"shadeMultiplyTexture\":{\"index\":0}}}}]}";
	GltfModelData data;
	std::string error;
	CHECK(ParseText(vrm1, data, error));
	CHECK(data.vrmVersion == 2 && data.materials.size() == 1);
	if (data.materials.size() == 1) {
		const GltfMaterial& m = data.materials[0];
		CHECK(m.toon);
		CHECK(m.shadeUsesTexture);
		CHECK_NEAR(m.shadeColor.y, 0.6f, 1e-6f);
		CHECK_NEAR(m.toonShadeMin, 0.0f, 1e-5f);
		CHECK_NEAR(m.toonShadeMax, 0.4f, 1e-5f);
	}

	// VRM 0.x: _ShadeShift で影、lerp(1, _ShadeShift, _ShadeToony) で明るい色 → 0 〜 0.1。色は sRGB からリニアへ
	const std::string vrm0 = "{\"asset\":{\"version\":\"2.0\"},\"extensions\":{\"VRM\":{\"materialProperties\":["
		"{\"name\":\"Other\",\"shader\":\"VRM/MToon\"},"
		"{\"name\":\"Body\",\"shader\":\"VRM/MToon\",\"floatProperties\":{\"_ShadeShift\":0,\"_ShadeToony\":0.9},"
		"\"vectorProperties\":{\"_ShadeColor\":[1,0.5,0.5,1]},\"textureProperties\":{\"_MainTex\":0}}]}}," + common +
		"\"materials\":[{\"name\":\"Body\",\"extensions\":{\"KHR_materials_unlit\":{}}}]}";
	error.clear();
	CHECK(ParseText(vrm0, data, error));
	CHECK(data.vrmVersion == 1 && data.materials.size() == 1);
	if (data.materials.size() == 1) {
		const GltfMaterial& m = data.materials[0];
		CHECK(m.toon);
		CHECK(!m.shadeUsesTexture); // _ShadeTexture がない: 影は色だけ
		CHECK_NEAR(m.shadeColor.x, 1.0f, 1e-5f);
		CHECK_NEAR(m.shadeColor.y, 0.21404f, 1e-4f);
		CHECK_NEAR(m.toonShadeMin, 0.0f, 1e-5f);
		CHECK_NEAR(m.toonShadeMax, 0.1f, 1e-5f);
	}

	// MToon でないもの
	const std::string plain = "{\"asset\":{\"version\":\"2.0\"}," + common + "\"materials\":[{\"name\":\"Body\"}]}";
	error.clear();
	CHECK(ParseText(plain, data, error));
	CHECK(data.materials.size() == 1 && !data.materials[0].toon);
}

TEST_CASE(Gltf_MToonOutlineOfVrm1AndVrm0) {
	TriangleParts parts = MakeTriangle();
	const std::string common =
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) +
		",\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(parts.buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + "],\"accessors\":[" + parts.accessors + "],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"material\":0}]}],\"nodes\":[{\"mesh\":0}],";

	// VRM 1.0: outlineWidthMode・outlineWidthFactor（メートル）・outlineColorFactor・outlineLightingMixFactor
	const std::string vrm1 = "{\"asset\":{\"version\":\"2.0\"},\"extensions\":{\"VRMC_vrm\":{}}," + common +
		"\"materials\":[{\"name\":\"Body\",\"extensions\":{\"VRMC_materials_mtoon\":{\"outlineWidthMode\":\"worldCoordinates\","
		"\"outlineWidthFactor\":0.003,\"outlineColorFactor\":[0.1,0.2,0.3],\"outlineLightingMixFactor\":0.5}}},"
		"{\"name\":\"Face\",\"extensions\":{\"VRMC_materials_mtoon\":{\"outlineWidthMode\":\"none\",\"outlineColorFactor\":[0.4,0,0]}}}]}";
	GltfModelData data;
	std::string error;
	CHECK(ParseText(vrm1, data, error));
	CHECK(data.materials.size() == 2);
	if (data.materials.size() == 2) {
		const GltfMaterial& body = data.materials[0];
		CHECK(body.outlineMode == GltfOutlineMode::kWorld);
		CHECK_NEAR(body.outlineWidth, 0.003f, 1e-6f);
		CHECK_NEAR(body.outlineColor.z, 0.3f, 1e-6f);
		CHECK_NEAR(body.outlineLightingMix, 0.5f, 1e-6f);
		const GltfMaterial& face = data.materials[1];
		CHECK(face.outlineMode == GltfOutlineMode::kNone);
		CHECK_NEAR(face.outlineColor.x, 0.4f, 1e-6f); // 輪郭線なしでも、色は読む（「すべてに付ける」で使う）
	}

	// VRM 0.x: _OutlineWidthMode（1 メートル、2 画面）・_OutlineWidth（1/100）・_OutlineColor（sRGB）
	const std::string vrm0 = "{\"asset\":{\"version\":\"2.0\"},\"extensions\":{\"VRM\":{\"materialProperties\":["
		"{\"name\":\"Body\",\"shader\":\"VRM/MToon\",\"floatProperties\":{\"_OutlineWidthMode\":2,\"_OutlineWidth\":0.5,\"_OutlineLightingMix\":1},"
		"\"vectorProperties\":{\"_OutlineColor\":[1,0.5,0,1]}}]}}," + common + "\"materials\":[{\"name\":\"Body\"}]}";
	error.clear();
	CHECK(ParseText(vrm0, data, error));
	CHECK(data.materials.size() == 1);
	if (data.materials.size() == 1) {
		const GltfMaterial& m = data.materials[0];
		CHECK(m.outlineMode == GltfOutlineMode::kScreen);
		CHECK_NEAR(m.outlineWidth, 0.005f, 1e-6f);
		CHECK_NEAR(m.outlineColor.x, 1.0f, 1e-5f);
		CHECK_NEAR(m.outlineColor.y, 0.21404f, 1e-4f);
	}
}

TEST_CASE(Gltf_BrokenFilesFailWithReason) {
	GltfModelData data;
	std::string error;
	CHECK(!ParseText("{ not json", data, error));
	CHECK(!error.empty());

	error.clear();
	CHECK(!ParseText("{\"asset\":{\"version\":\"2.0\"},\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]}", data, error));
	CHECK(error.find("KHR_draco_mesh_compression") != std::string::npos);

	// 頂点の番号が範囲の外
	TriangleParts parts = MakeTriangle();
	BufferBuilder bad;
	bad.AddFloats({ 0, 0, 0, 1, 0, 0, 0, 1, 0 });
	bad.AddU16({ 0, 1, 7 });
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":44,\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(bad.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + "],\"accessors\":[" + parts.accessors + "],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],\"nodes\":[{\"mesh\":0}]}";
	error.clear();
	CHECK(!ParseText(json, data, error));
	CHECK(!error.empty());

	// アクセサがバッファの外を指す
	const std::string outside =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":4,\"uri\":\"data:application/octet-stream;base64,AAAAAA==\"}],"
		"\"bufferViews\":[{\"buffer\":0,\"byteLength\":4}],"
		"\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],\"nodes\":[{\"mesh\":0}]}";
	error.clear();
	CHECK(!ParseText(outside, data, error));
	CHECK(!error.empty());

	// メッシュがない
	error.clear();
	CHECK(!ParseText("{\"asset\":{\"version\":\"2.0\"}}", data, error));

	// ファイルがない
	error.clear();
	CHECK(!LoadGltfFile("no/such/file.glb", data, error));
	CHECK(!error.empty());
}

TEST_CASE(Gltf_SpringBonesOfVrm1AndVrm0) {
	// 描けるメッシュ（三角形 1 つ。ノードの最後に置く）
	TriangleParts parts = MakeTriangle();
	const std::string mesh =
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) +
		",\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(parts.buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + "],\"accessors\":[" + parts.accessors + "],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],";
	// VRM 1.0: joints の最後は先の骨。当たり判定のまとまり・center・座標の向き（Z を反転）
	const std::string vrm1 = R"({"asset":{"version":"2.0"},)" + mesh + R"("nodes":[
		{"name":"Root","children":[1,4]},
		{"name":"Hair1","translation":[0,1,0],"children":[2]},
		{"name":"Hair2","translation":[0,-0.1,0],"children":[3]},
		{"name":"HairEnd","translation":[0,-0.1,0]},
		{"name":"Head","translation":[0,1.5,0]},{"mesh":0}],
		"extensions":{"VRMC_vrm":{},"VRMC_springBone":{
			"colliders":[{"node":4,"shape":{"sphere":{"offset":[0.1,0,0.2],"radius":0.1}}},
				{"node":4,"shape":{"capsule":{"offset":[0,0,0],"tail":[0,0.1,0.3],"radius":0.05}}},
				{"node":99,"shape":{"sphere":{"radius":1}}}],
			"colliderGroups":[{"colliders":[0,1,2]}],
			"springs":[{"name":"Hair","center":0,"colliderGroups":[0],"joints":[
				{"node":1,"stiffness":0.5,"gravityPower":0.2,"dragForce":0.3,"hitRadius":0.02,"gravityDir":[0,-1,0.5]},
				{"node":2},{"node":3}]}]}}})";
	GltfModelData data;
	std::string error;
	CHECK(ParseText(vrm1, data, error));
	const SpringBoneData& springs = data.springBones;
	CHECK(springs.colliders.size() == 2); // ないノードのものは使わない
	CHECK(springs.chains.size() == 1);
	if (springs.colliders.size() == 2 && springs.chains.size() == 1) {
		CHECK(springs.colliders[0].shape == SpringColliderShape::kSphere);
		CHECK_NEAR(springs.colliders[0].offset.x, 0.1f, 1e-6f);
		CHECK_NEAR(springs.colliders[0].offset.z, -0.2f, 1e-6f);
		CHECK(springs.colliders[1].shape == SpringColliderShape::kCapsule);
		CHECK_NEAR(springs.colliders[1].tail.z, -0.3f, 1e-6f);
		const SpringChain& chain = springs.chains[0];
		CHECK(chain.name == "Hair" && chain.center == 0);
		CHECK(chain.joints.size() == 2 && chain.tailNode == 3);
		CHECK(chain.colliders.size() == 2);
		if (chain.joints.size() == 2) {
			CHECK(chain.joints[0].node == 1);
			CHECK_NEAR(chain.joints[0].stiffness, 0.5f, 1e-6f);
			CHECK_NEAR(chain.joints[0].gravityPower, 0.2f, 1e-6f);
			CHECK_NEAR(chain.joints[0].dragForce, 0.3f, 1e-6f);
			CHECK_NEAR(chain.joints[0].gravityDir.z, -0.5f, 1e-6f);
			CHECK_NEAR(chain.joints[1].stiffness, 1.0f, 1e-6f); // 書いていない値は、VRM の決まりの値
			CHECK_NEAR(chain.joints[1].dragForce, 0.5f, 1e-6f);
		}
	}

	// VRM 0.x: 根元から下がすべて揺れる（枝分かれは別の列・子のない骨は 7cm 先）。値は Unity の座標
	const std::string vrm0 = R"({"asset":{"version":"2.0"},)" + mesh + R"("nodes":[
		{"name":"Root","children":[1,5]},
		{"name":"Skirt","translation":[0,1,0],"children":[2,3]},
		{"name":"SkirtA","translation":[0.1,-0.1,0]},
		{"name":"SkirtB","translation":[-0.1,-0.1,0],"children":[4]},
		{"name":"SkirtB2","translation":[0,-0.1,0]},
		{"name":"Leg","translation":[0,0.5,0]},{"mesh":0}],
		"extensions":{"VRM":{"secondaryAnimation":{
			"boneGroups":[{"comment":"Skirt","stiffiness":2,"gravityPower":0.1,"gravityDir":{"x":0,"y":-1,"z":0.5},
				"dragForce":0.7,"hitRadius":0.03,"center":-1,"bones":[1],"colliderGroups":[0]}],
			"colliderGroups":[{"node":5,"colliders":[{"offset":{"x":0.1,"y":0.2,"z":0.3},"radius":0.05}]}]}}}})";
	GltfModelData data0;
	CHECK(ParseText(vrm0, data0, error));
	const SpringBoneData& springs0 = data0.springBones;
	CHECK(springs0.chains.size() == 2);
	CHECK(springs0.colliders.size() == 1);
	if (springs0.chains.size() == 2 && springs0.colliders.size() == 1) {
		CHECK(springs0.chains[0].joints.size() == 2 && springs0.chains[0].joints[0].node == 1 && springs0.chains[0].joints[1].node == 2);
		CHECK(springs0.chains[0].tailNode == -1); // 子のない骨の先は、計算のときに 7cm 先にする
		CHECK(springs0.chains[1].joints.size() == 2 && springs0.chains[1].joints[0].node == 3 && springs0.chains[1].joints[1].node == 4);
		CHECK(springs0.chains[1].colliders.size() == 1);
		CHECK_NEAR(springs0.chains[0].joints[0].stiffness, 2.0f, 1e-6f); // "stiffiness"（VRM 0.x のつづり）
		CHECK_NEAR(springs0.chains[0].joints[0].hitRadius, 0.03f, 1e-6f);
		CHECK(springs0.chains[0].center == -1);
		// Unity の座標 → glTF（Z を反転）→ このエンジン（VRM 0.x は X を反転）
		CHECK_NEAR(springs0.colliders[0].offset.x, -0.1f, 1e-6f);
		CHECK_NEAR(springs0.colliders[0].offset.y, 0.2f, 1e-6f);
		CHECK_NEAR(springs0.colliders[0].offset.z, -0.3f, 1e-6f);
		CHECK_NEAR(springs0.chains[0].joints[0].gravityDir.z, -0.5f, 1e-6f);
	}
}

TEST_CASE(Gltf_ExpressionsOfVrm1AndVrm0) {
	// 三角形 1 つ + 表情の形 1 つ（頂点 0 を +Z に 1 動かす）
	TriangleParts parts = MakeTriangle();
	const size_t delta = parts.buffer.AddFloats({ 0, 0, 1, 0, 0, 0, 0, 0, 0 });
	const std::string mesh =
		"\"buffers\":[{\"byteLength\":" + std::to_string(parts.buffer.Bytes().size()) +
		",\"uri\":\"data:application/octet-stream;base64," + EncodeBase64(parts.buffer.Bytes()) + "\"}],"
		"\"bufferViews\":[" + parts.bufferViews + ",{\"buffer\":0,\"byteOffset\":" + std::to_string(delta) + ",\"byteLength\":36}],"
		"\"accessors\":[" + parts.accessors + ",{\"bufferView\":2,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}],"
		"\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1,\"targets\":[{\"POSITION\":2}]}]}],"
		"\"nodes\":[{\"name\":\"Face\",\"mesh\":0}],";
	// VRM 1.0: 表情は node と、形の番号で指定する
	const std::string vrm1 = R"({"asset":{"version":"2.0"},)" + mesh + R"("extensions":{"VRMC_vrm":{"expressions":{
		"preset":{"happy":{"morphTargetBinds":[{"node":0,"index":0,"weight":0.5}],"overrideBlink":"block"},
			"blink":{"isBinary":true,"morphTargetBinds":[{"node":0,"index":0,"weight":1}]}},
		"custom":{"wink":{"morphTargetBinds":[{"node":5,"index":0,"weight":1}]}}}}}})";
	GltfModelData data;
	std::string error;
	CHECK(ParseText(vrm1, data, error));
	CHECK(data.primitives.size() == 1);
	if (data.primitives.size() == 1) {
		const GltfPrimitive& primitive = data.primitives[0];
		CHECK(primitive.meshIndex == 0);
		CHECK(primitive.morphTargets.size() == 1);
		if (primitive.morphTargets.size() == 1 && primitive.morphTargets[0].positions.size() == 3) {
			CHECK_NEAR(primitive.morphTargets[0].positions[0].z, -1.0f, 1e-6f); // 位置と同じく Z を反転
			CHECK_NEAR(primitive.morphTargets[0].positions[1].z, 0.0f, 1e-6f);
		}
	}
	CHECK(data.expressions.size() == 3);
	if (data.expressions.size() == 3) {
		CHECK(data.expressions[0].name == "happy" || data.expressions[1].name == "happy");
		for (const GltfExpression& expression : data.expressions) {
			if (expression.name == "happy") {
				CHECK(expression.blocksBlink);
				CHECK(!expression.isBinary);
				CHECK(expression.binds.size() == 1 && expression.binds[0].mesh == 0 && expression.binds[0].index == 0);
				CHECK(expression.binds.size() == 1 && std::fabs(expression.binds[0].weight - 0.5f) < 1e-6f);
			} else if (expression.name == "blink") {
				CHECK(expression.isBinary);
			} else {
				CHECK(expression.name == "wink");
				CHECK(expression.binds.empty()); // ないノードは使わない
			}
		}
	}

	// VRM 0.x: blendShapeMaster（名前は VRM 1.0 の名前に直し、重みは 0〜100 → 0〜1）
	const std::string vrm0 = R"({"asset":{"version":"2.0"},)" + mesh + R"("extensions":{"VRM":{"blendShapeMaster":{"blendShapeGroups":[
		{"name":"Joy","presetName":"joy","binds":[{"mesh":0,"index":0,"weight":100}]},
		{"name":"A","presetName":"a","binds":[{"mesh":0,"index":0,"weight":50}]},
		{"name":"Smile2","presetName":"unknown","binds":[]}]}}}})";
	GltfModelData data0;
	CHECK(ParseText(vrm0, data0, error));
	CHECK(data0.expressions.size() == 3);
	if (data0.expressions.size() == 3) {
		CHECK(data0.expressions[0].name == "happy");
		CHECK(data0.expressions[1].name == "aa");
		CHECK(data0.expressions[1].binds.size() == 1 && std::fabs(data0.expressions[1].binds[0].weight - 0.5f) < 1e-6f);
		CHECK(data0.expressions[2].name == "Smile2"); // 決まった名前でないものは、付けた名前のまま
	}
}
