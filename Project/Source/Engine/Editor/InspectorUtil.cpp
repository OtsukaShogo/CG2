#include "InspectorUtil.h"

#include <charconv>
#include <cmath>
#include <numbers>

#include "Serialization/Json.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

namespace {

// float を、ファイルに書いたときに短くなる double にする（0.1f が 0.10000000149011612 にならないよう、float として最も短い10進数を経由する）
double ToCleanDouble(float value) {
	if (!std::isfinite(value)) {
		return 0.0;
	}
	char buffer[32];
	const auto [end, ec] = std::to_chars(buffer, buffer + sizeof(buffer), value);
	if (ec != std::errc{}) {
		return static_cast<double>(value);
	}
	double result = static_cast<double>(value);
	std::from_chars(buffer, end, result);
	return result;
}

JsonValue MakeNumberArray(const float* values, int count) {
	JsonValue array = JsonValue::MakeArray();
	for (int i = 0; i < count; ++i) {
		array.PushBack(JsonValue(ToCleanDouble(values[i])));
	}
	return array;
}

// obj[key] が count 個の数の配列なら out へ読む
bool ReadNumberArray(const JsonValue& obj, std::string_view key, float* out, int count) {
	const JsonValue* value = obj.IsObject() ? obj.Find(key) : nullptr;
	if (value == nullptr || !value->IsArray() || value->Size() != static_cast<size_t>(count)) {
		return false;
	}
	for (int i = 0; i < count; ++i) {
		if (!value->At(static_cast<size_t>(i)).IsNumber()) {
			return false;
		}
	}
	for (int i = 0; i < count; ++i) {
		out[i] = static_cast<float>(value->At(static_cast<size_t>(i)).AsNumber());
	}
	return true;
}

const JsonValue* FindNumber(const JsonValue& obj, std::string_view key) {
	const JsonValue* value = obj.IsObject() ? obj.Find(key) : nullptr;
	return (value != nullptr && value->IsNumber()) ? value : nullptr;
}

} // namespace

namespace InspectorJson {

void Write(JsonValue& obj, const std::string& key, float value) { obj.Set(key, JsonValue(ToCleanDouble(value))); }
void Write(JsonValue& obj, const std::string& key, int value) { obj.Set(key, JsonValue(value)); }
void Write(JsonValue& obj, const std::string& key, bool value) { obj.Set(key, JsonValue(value)); }
void Write(JsonValue& obj, const std::string& key, const Vector2& value) { obj.Set(key, MakeNumberArray(&value.x, 2)); }
void Write(JsonValue& obj, const std::string& key, const Vector3& value) { obj.Set(key, MakeNumberArray(&value.x, 3)); }
void Write(JsonValue& obj, const std::string& key, const Vector4& value) { obj.Set(key, MakeNumberArray(&value.x, 4)); }
void Write(JsonValue& obj, const std::string& key, const std::string& value) { obj.Set(key, JsonValue(value)); }

bool Read(const JsonValue& obj, std::string_view key, float& out) {
	const JsonValue* value = FindNumber(obj, key);
	if (value == nullptr) {
		return false;
	}
	out = static_cast<float>(value->AsNumber());
	return true;
}

bool Read(const JsonValue& obj, std::string_view key, int& out) {
	const JsonValue* value = FindNumber(obj, key);
	if (value == nullptr) {
		return false;
	}
	out = static_cast<int>(std::lround(value->AsNumber()));
	return true;
}

bool Read(const JsonValue& obj, std::string_view key, uint32_t& out) {
	const JsonValue* value = FindNumber(obj, key);
	if (value == nullptr || value->AsNumber() < 0.0) {
		return false;
	}
	out = static_cast<uint32_t>(std::llround(value->AsNumber()));
	return true;
}

bool Read(const JsonValue& obj, std::string_view key, bool& out) {
	const JsonValue* value = obj.IsObject() ? obj.Find(key) : nullptr;
	if (value == nullptr || !value->IsBool()) {
		return false;
	}
	out = value->AsBool();
	return true;
}

bool Read(const JsonValue& obj, std::string_view key, Vector2& out) { return ReadNumberArray(obj, key, &out.x, 2); }
bool Read(const JsonValue& obj, std::string_view key, Vector3& out) { return ReadNumberArray(obj, key, &out.x, 3); }
bool Read(const JsonValue& obj, std::string_view key, Vector4& out) { return ReadNumberArray(obj, key, &out.x, 4); }

bool Read(const JsonValue& obj, std::string_view key, std::string& out) {
	const JsonValue* value = obj.IsObject() ? obj.Find(key) : nullptr;
	if (value == nullptr || !value->IsString()) {
		return false;
	}
	out = value->AsString();
	return true;
}

} // namespace InspectorJson

#ifdef USE_IMGUI
namespace InspectorUI {

bool DragAngles3(const char* label, Vector3& radians, float speedDegrees) {
	constexpr float kToDegrees = 180.0f / std::numbers::pi_v<float>;
	Vector3 degrees = { radians.x * kToDegrees, radians.y * kToDegrees, radians.z * kToDegrees };
	if (!ImGui::DragFloat3(label, &degrees.x, speedDegrees, 0.0f, 0.0f, "%.1f°")) {
		return false;
	}
	radians = { degrees.x / kToDegrees, degrees.y / kToDegrees, degrees.z / kToDegrees };
	return true;
}

} // namespace InspectorUI
#endif

} // namespace Engine
