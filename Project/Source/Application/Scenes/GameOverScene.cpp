#include "GameOverScene.h"

#include <algorithm>
#include <cmath>

#include "../../Engine/Core/Framework.h"
#include "../../Engine/Core/WinApp.h"
#include "../../Engine/3D/CameraManager.h"
#include "../../Engine/Input/Input.h"
#include "../Game/GameAudio.h"
#include "../Game/GameInput.h"
#include "../Game/GameSession.h"
#include "../Game/ShooterConfig.h"

#ifdef USE_IMGUI
#include "External/imgui/imgui.h"
#endif

using namespace Engine;

namespace {

constexpr int kMaxKillMarks = 60;      // 表示する、赤い四角の最大数
constexpr int kMarksPerRow = 12;
constexpr float kMarkSize = 24.0f;
constexpr float kMarkGap = 8.0f;
constexpr float kTimeBarMax = 560.0f;  // 生存時間の棒の、最大の長さ（ピクセル）
constexpr float kTimeBarSeconds = 180.0f; // この秒数で、棒が最大の長さになる（全フェーズを通すと、2分半ほど）
constexpr float kPhaseMarkWidth = 80.0f;   // フェーズの四角の大きさ
constexpr float kPhaseMarkHeight = 30.0f;
constexpr float kPhaseMarkGap = 12.0f;
constexpr float kPhaseMarkTop = 380.0f;

} // namespace

void GameOverScene::Initialize() {
	AssetFactory* assetFactory = GetFramework()->GetAssetFactory();
	const float w = static_cast<float>(WinApp::kClientWidth);
	const float h = static_cast<float>(WinApp::kClientHeight);
	const Shooter::GameSession& session = Shooter::GameSession::Get();
	const Shooter::GameResult& result = session.GetLast();

	// クリアしたときは明るい紺、倒れたときは暗い赤
	const Vector4 backgroundColor = result.cleared ? Vector4{ 0.06f, 0.1f, 0.22f, 1.0f } : Vector4{ 0.13f, 0.04f, 0.05f, 1.0f };
	background_ = Shooter::CreateColorBox(assetFactory, 0.0f, 0.0f, w, h, backgroundColor);
	panel_ = Shooter::CreateColorBox(assetFactory, w * 0.5f - 340.0f, 90.0f, 680.0f, 540.0f, Vector4{ 0.04f, 0.02f, 0.03f, 0.75f });
	clearBand_ = Shooter::CreateColorBox(assetFactory, w * 0.5f - 340.0f, 90.0f, 680.0f, 14.0f, Vector4{ 1.0f, 0.8f, 0.25f, 1.0f });

	// フェーズ: 総数ぶんの四角を並べ、越えたフェーズを金色にする
	const float phaseRowWidth = static_cast<float>(result.phaseCount) * (kPhaseMarkWidth + kPhaseMarkGap) - kPhaseMarkGap;
	for (int i = 0; i < result.phaseCount; ++i) {
		const float x = w * 0.5f - phaseRowWidth * 0.5f + static_cast<float>(i) * (kPhaseMarkWidth + kPhaseMarkGap);
		const bool survived = i < result.phasesCleared;
		const Vector4 color = survived ? Vector4{ 1.0f, 0.8f, 0.25f, 1.0f } : Vector4{ 0.22f, 0.22f, 0.25f, 1.0f };
		phaseMarks_.push_back(Shooter::CreateColorBox(assetFactory, x, kPhaseMarkTop, kPhaseMarkWidth, kPhaseMarkHeight, color));
	}

	// ベストを更新したら、金色の帯を出す
	newBestBar_ = Shooter::CreateColorBox(assetFactory, w * 0.5f - 300.0f, 120.0f, 600.0f, 16.0f, Vector4{ 1.0f, 0.85f, 0.2f, 1.0f });

	// 撃破数: 1体につき、赤い四角を1つ（多すぎる場合は、上限まで）
	const int marks = (std::min)(result.kills, kMaxKillMarks);
	const float marksLeft = w * 0.5f - 300.0f;
	for (int i = 0; i < marks; ++i) {
		const float x = marksLeft + (i % kMarksPerRow) * (kMarkSize + kMarkGap);
		const float y = 170.0f + (i / kMarksPerRow) * (kMarkSize + kMarkGap);
		killMarks_.push_back(Shooter::CreateColorBox(assetFactory, x, y, kMarkSize, kMarkSize, Vector4{ 0.9f, 0.25f, 0.25f, 1.0f }));
	}

	// 生存時間: 緑の棒の長さ（背景の枠の中に、時間の割合ぶん）
	const float ratio = (std::clamp)(result.survivalTime / kTimeBarSeconds, 0.0f, 1.0f);
	timeBack_ = Shooter::CreateColorBox(assetFactory, w * 0.5f - 300.0f, 440.0f, kTimeBarMax + 8.0f, 30.0f, Vector4{ 0.2f, 0.2f, 0.22f, 1.0f });
	timeBar_ = Shooter::CreateColorBox(assetFactory, w * 0.5f - 296.0f, 444.0f, (std::max)(2.0f, kTimeBarMax * ratio), 22.0f, Vector4{ 0.3f, 0.85f, 0.45f, 1.0f });

	// 「もう一度」と「タイトルへ」（仮）
	retryPrompt_ = Shooter::CreateColorBox(assetFactory, w * 0.5f - 300.0f, 530.0f, 280.0f, 54.0f, Vector4{ 0.3f, 0.9f, 0.4f, 1.0f });
	titlePrompt_ = Shooter::CreateColorBox(assetFactory, w * 0.5f + 40.0f, 530.0f, 260.0f, 54.0f, Vector4{ 0.45f, 0.45f, 0.5f, 1.0f });

	Shooter::GameAudio::Get().PlayBgm(Shooter::BgmId::kResult);
	fade_.Initialize(assetFactory);
}

void GameOverScene::Leave(const char* nextScene) {
	nextScene_ = nextScene;
	Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kConfirm);
	fade_.StartFadeOut();
}

void GameOverScene::Update() {
	Framework* framework = GetFramework();
	const float deltaTime = framework->GetDeltaTime();
	elapsed_ += deltaTime;
	const Shooter::GameSession& session = Shooter::GameSession::Get();

#ifdef USE_IMGUI
	ImGui::Begin("Result");
	const Shooter::GameResult& last = session.GetLast();
	const Shooter::GameResult& best = session.GetBest();
	ImGui::Text("%s", last.cleared ? "GAME CLEAR!" : "GAME OVER");
	ImGui::Text("Phases: %d / %d   Kills: %d   Time: %.1f s%s", last.phasesCleared, last.phaseCount, last.kills, last.survivalTime, session.IsLastNewBest() ? "   NEW BEST!" : "");
	ImGui::Text("Best:  %s  %d phases   %d kills   %.1f s", best.cleared ? "CLEAR" : "-", best.phasesCleared, best.kills, best.survivalTime);
	ImGui::Text("Enter / Space / Click / Start / A : Retry");
	ImGui::Text("Esc / Backspace / B : Back to title");
	ImGui::End();
#endif

	// 決定でもう一度、戻るでタイトルへ（開始直後は受け付けない。暗転に入ったら、二重に要求しない）
	if (!nextScene_ && elapsed_ > Shooter::Config::kSceneInputLockTime) {
		Input* input = framework->GetInput();
		if (Shooter::IsConfirmPressed(input)) {
			Leave("Game");
		} else if (Shooter::IsBackPressed(input)) {
			Leave("Title");
		}
	}
	fade_.Update(deltaTime);
	if (nextScene_ && fade_.IsFadeOutFinished()) {
		ChangeScene(nextScene_);
	}

	const float pulse = 0.55f + 0.45f * (0.5f + 0.5f * std::sin(elapsed_ * 4.0f));
	retryPrompt_->SetColor(Vector4{ 0.3f * pulse, 0.9f * pulse, 0.4f * pulse, 1.0f });
}

void GameOverScene::Draw(ID3D12GraphicsCommandList* commandList) {
	(void)commandList; // スプライトはSpriteCommonが今フレームのコマンドリストを使う
	Framework* framework = GetFramework();
	framework->GetSpriteCommon()->PreDraw(BlendMode::kNormal);

	background_->Draw();
	panel_->Draw();
	if (Shooter::GameSession::Get().GetLast().cleared) {
		clearBand_->Draw();
	}
	if (Shooter::GameSession::Get().IsLastNewBest()) {
		newBestBar_->Draw();
	}
	for (auto& mark : killMarks_) {
		mark->Draw();
	}
	for (auto& mark : phaseMarks_) {
		mark->Draw();
	}
	timeBack_->Draw();
	timeBar_->Draw();
	retryPrompt_->Draw();
	titlePrompt_->Draw();
	fade_.Draw();
}

void GameOverScene::Finalize() {
	killMarks_.clear();
	phaseMarks_.clear();
}
