#pragma once
#include "Arena.h"
#include "GameParams.h"
#include "../../Engine/3D/Camera.h"
#include "../../Engine/Math/Vector3.h"

namespace Engine { class Framework; }

namespace Shooter {

/// <summary>
/// メニューの画面（タイトル・クリア・ゲームオーバー）の背景に、ゲームと同じステージ（ネオンの床と壁）を、
/// 斜め上からの透視投影のカメラで映す。カメラの設定は、Finalize で、元に戻す
/// </summary>
class StageBackdrop {
public:
	/// <summary>
	/// ステージを作り、カメラを設定する
	/// </summary>
	/// <param name="arena">ステージの広さ</param>
	/// <param name="focus">カメラが見る点</param>
	/// <param name="pitch">見下ろす角度（ラジアン）</param>
	/// <param name="distance">見る点からの距離</param>
	void Initialize(Engine::Framework* framework, const ArenaParams& arena, const Engine::Vector3& focus, float pitch, float distance);

	/// <summary>
	/// カメラが見る点を変える（次の Update で、カメラに反映する）
	/// </summary>
	void SetFocus(const Engine::Vector3& focus);

	/// <summary>
	/// カメラの水平の向きを変える（見る点の周りを、回り込む）
	/// </summary>
	void SetYaw(float yaw);

	/// <summary>
	/// カメラと、ステージの光る線を、進める
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// 3D の描画の準備をして、ステージを描く（続けて、ほかの 3D のモデルも描ける）
	/// </summary>
	void Draw();

	/// <summary>
	/// カメラの設定を、Initialize の前に戻す（シーンの Finalize で呼ぶ）
	/// </summary>
	void Finalize();

private:
	Engine::Framework* framework_ = nullptr;
	Arena arena_;

	// 他のシーンのために、終了時に戻すカメラの設定
	Engine::ProjectionType savedProjection_ = Engine::ProjectionType::kPerspective;
	float savedOrthoHeight_ = 10.0f;
	Engine::Vector3 savedTranslate_ = { 0.0f, 0.0f, -10.0f };
};

} // namespace Shooter
