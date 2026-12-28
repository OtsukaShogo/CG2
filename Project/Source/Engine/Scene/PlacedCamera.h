#pragma once
#include "PlacedObject.h"

namespace Engine {

/// <summary>
/// エディタで置くカメラ（データだけのシーン PlacementScene が、ゲームのカメラとして使う）。
/// 位置・回転がカメラの位置・向き（+Z が前）。コードのシーンでも、FindPlacedObject&lt;PlacedCamera&gt; で取り出して使える
/// </summary>
class PlacedCamera : public PlacedObject {
public:
	static constexpr const char* kTypeName = "Camera";

	float fovY_ = 0.45f;     //!< 縦の画角（ラジアン）
	float nearClip_ = 0.1f;
	float farClip_ = 1000.0f;

	[[nodiscard]] Vector4 GetMarkerColor() const override { return { 1.0f, 0.85f, 0.2f, 1.0f }; }

protected:
	void OnProperties(InspectorFields& fields) override {
		fields.Angle("FovY", fovY_, 5.0f, 170.0f);
		fields.Float("Near", nearClip_, 0.01f, 0.001f, 100.0f);
		fields.Float("Far", farClip_, 1.0f, 1.0f, 100000.0f);
	}
};

} // namespace Engine
