#pragma once
#include <memory>
#include <vector>

#include "Scene/Scene.h"
#include "Core/PipelineStateManager.h"
#include "Graphics/TextureManager.h"
#include "3D/Object3d.h"
#include "3D/Model.h"
#include "3D/ParticleEmitter.h"
#include "2D/Sprite.h"
#include "Audio/AudioManager.h"
#include "Math/WorldTransform.h"
#include "Scene/PlacedObject.h"

/// <summary>
/// エディタで置ける型の例（デモ）。何も描かず、DemoScene がデバッグ線の球で表示する。
/// Game::OnInitialize で RegisterPlaceable<DemoBeacon>("DemoBeacon", "目印（デモ）") と登録している
/// </summary>
class DemoBeacon : public Engine::PlacedObject {
public:
	float radius_ = 0.5f;
	Engine::Vector4 color_ = { 1.0f, 0.8f, 0.2f, 1.0f };
	bool pulse_ = true; // 大きさを揺らす

protected:
	void OnProperties(Engine::InspectorFields& fields) override {
		fields.Float("Radius", radius_, 0.01f, 0.05f, 10.0f);
		fields.Color("Color", color_);
		fields.Bool("Pulse", pulse_);
	}
};

/// <summary>
/// 動作確認用のデモシーン（現在は球を描画して鏡面反射を確認する）
/// </summary>
class DemoScene : public Engine::Scene {
public:
	void Initialize() override;
	void Update() override;
	void DrawImGui() override;
	void Draw(ID3D12GraphicsCommandList* commandList) override;
	void Finalize() override;

private:
	Engine::TextureHandle tex_;
	Engine::TextureHandle sphereTex_;
	Engine::Sound soundData1_;                              // 読み込んだ音声（SoundLoader と共有）
	Engine::VoiceId voice1_ = Engine::kInvalidVoiceId;      // 再生中の音声の識別子

	std::shared_ptr<Engine::Model> sphereModel_;
	std::unique_ptr<Engine::Object3d> sphere_;
	std::unique_ptr<Engine::Sprite> sprite_;

	// パーティクルの使用例
	// ・炎: グループの「出し方の初期値」で、球の上から出し続ける
	// ・火の粉: 同じグループに、エミッタだけの出し方（全方向へ速く）で出す
	// ・風: 球の上の範囲に置いた場で、炎と火の粉を横へ流す（ImGui で切り替え）
	static constexpr const char* kFireGroup = "DemoFire";
	static constexpr const char* kWindField = "DemoWind";
	Engine::ParticleEmitter fireEmitter_;
	Engine::ParticleEmitter sparkEmitter_;

	// テンプレートの使用例
	// ・標準テンプレート5種類から、それぞれグループを作り、ImGui で選んだものを一定間隔で出す
	// ・破片は、形（立方体・球・obj）を ImGui で差し替えられる
	// ・らせん: キラキラのテンプレートをコピーし、更新処理を差し込んで、回りながら上がる動きにする
	static constexpr const char* kTemplateGroups[] = { "Demo.Fire", "Demo.Spark", "Demo.Smoke", "Demo.Explosion", "Demo.Sparkle", "Demo.Debris" };
	static constexpr const char* kTemplateNames[] = { "Fire", "Spark", "Smoke", "Explosion", "Sparkle", "Debris" };
	static constexpr float kTemplateIntervals[] = { 1.0f / 60.0f, 0.8f, 0.8f, 0.8f, 0.8f, 0.8f }; // 炎は出し続ける
	static constexpr int kTemplateCount = 6;
	static constexpr int kDebrisIndex = 5;
	static constexpr const char* kSpiralGroup = "Demo.Spiral";
	int selectedTemplate_ = 0;
	bool autoEmitTemplate_ = true;
	float templateInterval_ = kTemplateIntervals[0];
	float templateTimer_ = 0.0f;
	float beaconTime_ = 0.0f; // 置いた目印（DemoBeacon）を揺らす時間
	Engine::Vector3 templatePosition_ = { -3.0f, 0.0f, 0.0f };
	int debrisShape_ = 0; // 0: 立方体, 1: 球, 2: obj（axis.obj）
	Engine::ParticleEmitter spiralEmitter_;

	Engine::WorldTransform uvTransformSprite_{
		{ 1.0f, 1.0f, 1.0f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f },
	};

	int currentBlendMode_ = static_cast<int>(Engine::BlendMode::kNormal); // スプライト描画用

	Engine::Vector3 followTarget_ = { 0.0f, 0.0f, 0.0f }; // 追従カメラの確認用ターゲット
};
