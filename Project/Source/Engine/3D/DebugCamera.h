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
	// 初めの位置と向き（「エディタカメラを戻す」で、ここに戻る）
	static constexpr Vector3 kDefaultTranslate = { 0.0f, 0.0f, -10.0f };
	static constexpr Vector3 kDefaultRotate = { 0.0f, 0.0f, 0.0f };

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
	/// <param name="acceptInput">false なら操作を受け付けず、行列の更新だけをする（エディタで、マウスがビューポートの外にあるときなど）</param>
	void Update(bool acceptInput = true);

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

	/// <summary>
	/// 向きはそのままで、指定した点が画面の中央に、指定した距離で見えるように移動する（エディタの「フォーカス」）
	/// </summary>
	/// <param name="target">見る点</param>
	/// <param name="distance">点からの距離</param>
	void Focus(const Vector3& target, float distance);

	/// <summary>
	/// 位置と向き（回転。ラジアン）を決める（エディタの設定から戻すとき）
	/// </summary>
	void SetPose(const Vector3& translate, const Vector3& rotate);

	/// <summary>
	/// 初めの位置と向き（kDefaultTranslate / kDefaultRotate）に戻す
	/// </summary>
	void ResetPose() { SetPose(kDefaultTranslate, kDefaultRotate); }

private:
	const Input* input_ = nullptr;
	Camera camera_;

	static constexpr float kRotateSpeed = 0.005f;
	static constexpr float kZoomSpeed   = 0.0025f; // ホイール 1 目盛り（120）で 0.3m
	static constexpr float kPanSpeed    = 0.01f;
	static constexpr float kMoveSpeed   = 0.03f;   // WASD: 1 フレームで 3cm（1 秒で 1.8m）
};

} // namespace Engine
