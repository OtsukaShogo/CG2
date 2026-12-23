#pragma once
#include "Camera.h"
#include "Math/Matrix4x4.h"

namespace Engine {

class Input;

/// <summary>
/// マウス・キーボード操作でカメラを自由に動かせるデバッグ用カメラクラス
/// </summary>
class DebugCamera {
public:
	DebugCamera() = default;
	~DebugCamera() = default;

	/// <summary>
	/// デバッグカメラを初期化する
	/// </summary>
	/// <param name="input">カメラ操作に使う入力</param>
	void Initialize(const Input* input);

	/// <summary>
	/// 入力に応じてカメラの移動・回転・ズームを更新する
	/// </summary>
	void Update();

	/// <summary>
	/// ビュープロジェクション行列を取得する
	/// </summary>
	/// <returns>ビュープロジェクション行列</returns>
	const Matrix4x4& GetViewProjection() const { return camera_.GetViewProjectionMatrix(); }

	/// <summary>
	/// カメラの回転行列を取得する
	/// </summary>
	/// <returns>カメラの回転行列</returns>
	const Matrix4x4& GetRotateMatrix() const { return camera_.GetRotateMatrix(); }

	/// <summary>
	/// 内部のカメラを取得する
	/// </summary>
	/// <returns>デバッグカメラが使っているカメラ</returns>
	const Camera& GetCamera() const { return camera_; }

private:
	const Input* input_ = nullptr;
	Camera camera_;

	static constexpr float kRotateSpeed = 0.005f;
	static constexpr float kZoomSpeed   = 0.01f;
	static constexpr float kPanSpeed    = 0.01f;
	static constexpr float kMoveSpeed   = 0.1f;
};

} // namespace Engine
