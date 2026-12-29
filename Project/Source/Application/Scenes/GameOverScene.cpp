#include "GameOverScene.h"
#include "SceneNames.h"

#include <cmath>

#include "Core/Framework.h"
#include "Core/WinApp.h"
#include "Input/Input.h"
#include "Game/GameAudio.h"
#include "Game/GameParams.h"
#include "Game/GameInput.h"
#include "Game/GameSession.h"
#include "Game/ShooterConfig.h"

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

using namespace Engine;

namespace {

// 配置（ピクセル。画面の上からの位置。選択肢は、タイトル画面と同じ位置）
constexpr float kHeadlineCenterY = 290.0f; // 「CLEAR」「GAME OVER」の中心
constexpr float kMenuTop = 520.0f;         // 最初の選択肢（RETRY）の上端
constexpr float kMenuSpacing = 62.0f;      // 選択肢の間隔
constexpr float kHeadlinePulse = 0.04f;    // 文字が、ゆっくり脈打つ大きさの幅

// 背景のステージの映し方: ステージの中心を、斜め上から見下ろし、ゆっくり回り込む
constexpr float kCameraPitch = 0.75f;      // 見下ろす角度（ラジアン）
constexpr float kCameraDistance = 22.0f;   // ステージの中心からの距離
constexpr float kCameraOrbitSpeed = 0.12f; // 回り込む速さ（ラジアン/秒）

} // namespace

void GameOverScene::Initialize() {
	AssetFactory* assetFactory = GetFramework()->GetAssetFactory();
	const float w = static_cast<float>(WinApp::kClientWidth);
	const float h = static_cast<float>(WinApp::kClientHeight);
	const bool cleared = mode_ == Mode::kClear;

	// 背景: ゲームと同じステージ（自機は置かない）。その上に、半透明の色を重ねる（クリアは紺、ゲームオーバーは暗い赤）
	backdrop_.Initialize(GetFramework(), context_.params->Current().arena, Vector3{ 0.0f, 0.0f, 0.0f }, kCameraPitch, kCameraDistance);
	background_ = Shooter::CreateColorBox(assetFactory, 0.0f, 0.0f, w, h,
		cleared ? Vector4{ 0.02f, 0.04f, 0.12f, 0.45f } : Vector4{ 0.14f, 0.0f, 0.03f, 0.5f });

	// 中央の文字（画像の中心を基準に、脈打たせる）
	headline_ = assetFactory->CreateSprite(assetFactory->LoadTexture(cleared ? "Resource/UI/result_clear.png" : "Resource/UI/result_gameover.png"));
	headline_->SetAnchorPoint(Vector2{ 0.5f, 0.5f });
	headlineSize_ = headline_->GetSize();
	headline_->SetPosition(Vector2{ w * 0.5f, kHeadlineCenterY });

	// 選択肢: RETRY・TITLE（見た目と操作は、タイトル画面と同じ）
	menu_.Initialize(assetFactory, context_.audio, { "Resource/UI/menu_retry.png", "Resource/UI/menu_title.png" }, kMenuTop, kMenuSpacing);

	context_.audio->PlayBgm(cleared ? Shooter::BgmId::kClear : Shooter::BgmId::kGameOver);
	fade_.Initialize(assetFactory, Shooter::Config::kFadeInTime);
}

void GameOverScene::Update() {
	Framework* framework = GetFramework();
	const float deltaTime = framework->GetDeltaTime();
	elapsed_ += deltaTime;

	// 選ぶ・決める（開始直後は受け付けない。決めたあとは、二重に受け付けない）
	const bool acceptInput = !nextScene_ && elapsed_ > Shooter::Config::kSceneInputLockTime;
	const int decided = menu_.Update(deltaTime, framework->GetInput(), acceptInput);
	if (decided >= 0) {
		nextScene_ = decided == kMenuRetry ? SceneNames::kGame : SceneNames::kTitle; // もう一度は、チュートリアルを飛ばして、ゲームから
		fade_.StartFadeOut(Shooter::Config::kFadeOutTime);
	}
	fade_.Update(deltaTime);
	if (nextScene_ && fade_.IsFadeOutFinished()) {
		ChangeScene(nextScene_);
	}

	// 背景: カメラが、ステージの周りを、ゆっくり回り込む
	cameraYaw_ += kCameraOrbitSpeed * deltaTime;
	backdrop_.SetYaw(cameraYaw_);
	backdrop_.Update(deltaTime);

	// 中央の文字を、ゆっくり脈打たせる
	const float scale = 1.0f + kHeadlinePulse * std::sin(elapsed_ * 2.5f);
	headline_->SetSize(Vector2{ headlineSize_.x * scale, headlineSize_.y * scale });
}

void GameOverScene::DrawImGui() {
#ifdef USE_IMGUI
	const Shooter::GameSession& session = *context_.session;
	const Shooter::GameResult& last = session.GetLast();
	const Shooter::GameResult& best = session.GetBest();
	ImGui::Begin("Result");
	ImGui::Text("%s", mode_ == Mode::kClear ? "CLEAR" : "GAME OVER");
	ImGui::Text("Phases: %d / %d   Kills: %d   Time: %.1f s%s", last.phasesCleared, last.phaseCount, last.kills, last.survivalTime, session.IsLastNewBest() ? "   NEW BEST!" : "");
	ImGui::Text("Best:  %s  %d phases   %d kills   %.1f s", best.cleared ? "CLEAR" : "-", best.phasesCleared, best.kills, best.survivalTime);
	ImGui::Text("W/S / Up/Down / D-pad / Left stick : Select   Space / A : Decide");
	ImGui::End();
#endif
}

void GameOverScene::Draw(ID3D12GraphicsCommandList* commandList) {
	(void)commandList; // 3Dは Object3dCommon、スプライトは SpriteCommon が、今フレームのコマンドリストを使う
	backdrop_.Draw();
	GetFramework()->GetSpriteCommon()->PreDraw(BlendMode::kNormal);
	background_->Draw();
	headline_->Draw();
	menu_.Draw();
	fade_.Draw(); // 暗転は、最後に重ねる
}

void GameOverScene::Finalize() {
	// カメラは、シーンをまたいで残るので、設定を変えたままにならないようにする
	backdrop_.Finalize();
}
