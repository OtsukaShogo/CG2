#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include "Math/Vector2.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"

namespace Engine {

class JsonValue;

/// <summary>
/// 上書きの保存（IInspectable::SaveOverride / LoadOverride）で使う、値と JSON の変換
/// ・Write … obj[key] に値を書く（ベクトルは数の配列）
/// ・Read  … obj[key] があり、型が合っていれば out に読む（なければ out はそのまま。読めたら true）
/// </summary>
namespace InspectorJson {

void Write(JsonValue& obj, const std::string& key, float value);
void Write(JsonValue& obj, const std::string& key, int value);
void Write(JsonValue& obj, const std::string& key, bool value);
void Write(JsonValue& obj, const std::string& key, const Vector2& value);
void Write(JsonValue& obj, const std::string& key, const Vector3& value);
void Write(JsonValue& obj, const std::string& key, const Vector4& value);
void Write(JsonValue& obj, const std::string& key, const std::string& value);

bool Read(const JsonValue& obj, std::string_view key, float& out);
bool Read(const JsonValue& obj, std::string_view key, int& out);
bool Read(const JsonValue& obj, std::string_view key, uint32_t& out);
bool Read(const JsonValue& obj, std::string_view key, bool& out);
bool Read(const JsonValue& obj, std::string_view key, Vector2& out);
bool Read(const JsonValue& obj, std::string_view key, Vector3& out);
bool Read(const JsonValue& obj, std::string_view key, Vector4& out);
bool Read(const JsonValue& obj, std::string_view key, std::string& out);

} // namespace InspectorJson

#ifdef USE_IMGUI
/// <summary>
/// 詳細パネル（IInspectable::DrawInspector）で使う ImGui の部品
/// </summary>
namespace InspectorUI {

/// <summary>
/// 角度（ラジアンで持つ Vector3）を、度で表示して編集する
/// </summary>
/// <returns>値を変えた場合は true</returns>
bool DragAngles3(const char* label, Vector3& radians, float speedDegrees = 0.5f);

} // namespace InspectorUI
#endif

} // namespace Engine
