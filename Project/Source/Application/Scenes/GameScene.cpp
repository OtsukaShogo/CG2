#include "GameScene.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "../../Engine/Core/Framework.h"
#include "../../Engine/3D/CameraManager.h"
#include "../../Engine/Core/WinApp.h"
#include "../../Engine/DebugTools/DebugDraw.h"
#include "../../Engine/Input/Input.h"
#include "../Game/FeedbackSpec.h"
#include "../Game/GameAudio.h"
#include "../Game/GameInput.h"
#include "../Game/GameParams.h"
#include "../Game/GameSession.h"
#include "../Game/PlayerMath.h"
#include "../Game/ShooterConfig.h"

#ifdef USE_IMGUI
#include "External/imgui/imgui.h"
#endif

using namespace Engine;

namespace {

// 調整値（アプリ全体で1つ。起動時に、ファイルから読んである）
const Shooter::GameParams& Params() {
	return Shooter::GameParamsStore::Get().Current();
}

// ポーズのメニューの項目（上から並ぶ順）
enum PauseItem {
	kPauseResume, // 続ける
	kPauseRetry,  // 最初からやり直す（チュートリアルでは、SKIP: チュートリアルを飛ばして、ゲームへ）
	kPauseTitle,  // タイトルへ戻る
};

// ポーズのメニューの配置（ピクセル）
constexpr float kPausePanelWidth = 600.0f;
constexpr float kPausePanelHeight = 400.0f;
constexpr float kPauseTitleTop = 28.0f;     // パネルの上から、「PAUSE」まで
constexpr float kPauseItemsTop = 140.0f;    // パネルの上から、最初の項目まで
constexpr float kPauseItemSpacing = 70.0f;  // 項目の間隔
constexpr float kPauseHighlightMargin = 40.0f; // 帯の、パネルの左右からの余白
constexpr float kPauseHintBottom = 20.0f;   // パネルの下から、操作の説明まで
constexpr float kSkipLabelGap = 10.0f;      // 左上の、ポーズの操作から「SKIP」までの間隔（チュートリアル）

// 文字の画像を読み、中央揃えのスプライトにする（位置は、あとで決める）
std::unique_ptr<Sprite> CreateLabel(AssetFactory* assetFactory, const char* path) {
	return assetFactory->CreateSprite(assetFactory->LoadTexture(path));
}

// ハートの画像のスプライト（大きさは、HUD のハートの大きさにそろえる）
std::unique_ptr<Sprite> CreateHeart(AssetFactory* assetFactory, const char* path) {
	std::unique_ptr<Sprite> heart = assetFactory->CreateSprite(assetFactory->LoadTexture(path));
	heart->SetSize(Vector2{ Shooter::Config::kHeartSize, Shooter::Config::kHeartSize });
	return heart;
}

// 左下の HUD（上から、ハート・弾の残数・操作のキー・ボタン）の、上端。画面の下端から、余白を空けて、積み上げる
float HudTop() {
	const float controlsHeight = Shooter::Config::kControlsRowHeight * static_cast<float>(Shooter::Config::kControlsRowCount)
		+ Shooter::Config::kControlsRowGap * static_cast<float>(Shooter::Config::kControlsRowCount - 1);
	const float hudHeight = Shooter::Config::kHeartSize + Shooter::Config::kAmmoTopGap + Shooter::Config::kAmmoIconSize
		+ Shooter::Config::kControlsTopGap + controlsHeight;
	return static_cast<float>(WinApp::kClientHeight) - Shooter::Config::kHudMargin - hudHeight;
}

// i 番目のハートの、左上の位置
Vector2 HeartPosition(int index) {
	return Vector2{ Shooter::Config::kHudMargin + static_cast<float>(index) * (Shooter::Config::kHeartSize + Shooter::Config::kHeartGap), HudTop() };
}

// 弾の残数の印の、上端（ハートの下）
float AmmoTop() {
	return HudTop() + Shooter::Config::kHeartSize + Shooter::Config::kAmmoTopGap;
}

// i 番目の弾の残数の印の、左上の位置
Vector2 AmmoPosition(int index) {
	return Vector2{ Shooter::Config::kHudMargin + static_cast<float>(index) * (Shooter::Config::kAmmoIconSize + Shooter::Config::kAmmoIconGap), AmmoTop() };
}

// 弾の残数の印の色
const Vector4 kAmmoReadyColor = { 0.35f, 0.6f, 1.0f, 1.0f };   // 撃てる: 青（撃ったばかりの弾の色）
const Vector4 kAmmoOutColor = { 0.4f, 0.42f, 0.6f, 0.7f };     // 飛んでいる・戻ってくる途中: 青みの灰色の輪
const Vector4 kAmmoRestingColor = { 1.0f, 0.5f, 0.15f, 1.0f }; // 止まって回収待ち: 橙の輪（点滅して、回収を促す）

// ネオンのハートの色
const Vector4 kHeartFullColor = { 1.0f, 0.25f, 0.55f, 1.0f };  // 残っている: ピンク
const Vector4 kHeartEmptyColor = { 0.4f, 0.42f, 0.6f, 0.7f };  // 失った: 青みの灰色（枠だけ）

// 画像を読み、中心を基準に拡大・縮小できるスプライトにする（フェーズの開始の文字・カウント）
GameScene::AnnounceSprite CreateAnnounceSprite(AssetFactory* assetFactory, const std::string& path) {
	GameScene::AnnounceSprite result;
	result.sprite = assetFactory->CreateSprite(assetFactory->LoadTexture(path));
	result.sprite->SetAnchorPoint(Vector2{ 0.5f, 0.5f });
	result.baseSize = result.sprite->GetSize();
	return result;
}

// 中心の位置・倍率・不透明度を、スプライトに反映する
void PlaceAnnounceSprite(GameScene::AnnounceSprite& target, const Vector2& center, float scale, float alpha) {
	target.sprite->SetSize(Vector2{ target.baseSize.x * scale, target.baseSize.y * scale });
	target.sprite->SetPosition(center);
	target.sprite->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, alpha }); // 色は画像に焼き込んであるので、白（透明度だけ変える）
}

// スプライトを、横は画面の中央、縦は top の位置に置く
void PlaceCentered(Sprite& sprite, float top) {
	const float width = sprite.GetSize().x;
	sprite.SetPosition(Vector2{ (static_cast<float>(WinApp::kClientWidth) - width) * 0.5f, top });
}

} // namespace

void GameScene::Initialize() {
	Framework* framework = GetFramework();
	AssetFactory* assetFactory = framework->GetAssetFactory();
	const Shooter::GameParams* params = &Params(); // 各システムは、毎フレーム、ここを読む（調整の画面で書き換えると、すぐに効く）

	arena_.Initialize(assetFactory, params->arena);
	appliedArena_ = params->arena;
	player_.Initialize(assetFactory, Vector3{ 0.0f, 0.0f, 0.0f }, params);
	bullets_.Initialize(assetFactory, Shooter::Config::kBulletPoolCapacity, params);
	effects_.Initialize(framework);
	enemies_.Initialize(assetFactory, Shooter::Config::kEnemyPoolCapacity, params);
	enemyShots_.Initialize(assetFactory, Shooter::Config::kEnemyShotPoolCapacity, params);

	// 照準: 地面に置く、薄い円盤（光を受けず、常に見えるようにする）
	reticle_.Initialize(assetFactory);

	// HUD: 残機のハート（左上に、残機の数だけ並べる。並べるのは UpdateHud）と、倒れたときに画面を赤く染める板
	heartPop_ = CreateHeart(assetFactory, "Resource/UI/heart_full.png");
	deathOverlay_ = assetFactory->CreateSprite(static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight));
	deathOverlay_->SetColor(Vector4{ 0.7f, 0.05f, 0.05f, 0.35f });
	flashOverlay_ = assetFactory->CreateSprite(static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight));
	UpdateHud(0.0f);

	// HUD: 操作のキー・ボタン（画像）。左下に、上から、ハート・弾の残数・操作の順。操作は、移動・射撃・回収の順に、1行ずつ並べる
	{
		const char* controlPaths[Shooter::Config::kControlsRowCount] = { "Resource/UI/control_move.png", "Resource/UI/control_fire.png", "Resource/UI/control_recall.png" };
		float top = AmmoTop() + Shooter::Config::kAmmoIconSize + Shooter::Config::kControlsTopGap;
		for (const char* path : controlPaths) {
			controlRows_.push_back(CreateLabel(assetFactory, path));
			controlRows_.back()->SetPosition(Vector2{ Shooter::Config::kHudMargin, top });
			controlRows_.back()->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, 0.85f });
			top += Shooter::Config::kControlsRowHeight + Shooter::Config::kControlsRowGap;
		}
	}
	// HUD: ポーズの操作（[ESC] / メニューボタン）を、左上に
	pauseControl_ = CreateLabel(assetFactory, "Resource/UI/control_pause.png");
	pauseControl_->SetPosition(Vector2{ Shooter::Config::kHudMargin, Shooter::Config::kHudMargin });
	pauseControl_->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, 0.85f });
	// チュートリアルでは、ポーズの操作の横に「SKIP」（ポーズのメニューから、チュートリアルを飛ばせることを示す）
	skipControl_ = CreateLabel(assetFactory, "Resource/UI/control_skip.png");
	skipControl_->SetPosition(Vector2{ Shooter::Config::kHudMargin + pauseControl_->GetSize().x + kSkipLabelGap, Shooter::Config::kHudMargin });
	skipControl_->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, 0.85f });

	// ポーズのメニュー: 暗くする板・背景・文字（文字は、画像）。項目の位置は、上から順に並べる
	{
		const float w = static_cast<float>(WinApp::kClientWidth);
		const float h = static_cast<float>(WinApp::kClientHeight);
		const float panelLeft = (w - kPausePanelWidth) * 0.5f;
		const float panelTop = (h - kPausePanelHeight) * 0.5f;
		pauseDim_ = Shooter::CreateColorBox(assetFactory, 0.0f, 0.0f, w, h, Vector4{ 0.0f, 0.0f, 0.02f, 0.55f });
		pausePanel_ = Shooter::CreateColorBox(assetFactory, panelLeft, panelTop, kPausePanelWidth, kPausePanelHeight, Vector4{ 0.05f, 0.06f, 0.1f, 0.92f });
		pauseTitle_ = CreateLabel(assetFactory, "Resource/UI/pause_title.png");
		PlaceCentered(*pauseTitle_, panelTop + kPauseTitleTop);
		// 2つ目の項目は、ゲームでは RETRY、チュートリアルでは SKIP
		const char* itemPaths[kPauseItemCount] = { "Resource/UI/pause_resume.png",
			IsTutorial() ? "Resource/UI/pause_skip.png" : "Resource/UI/pause_retry.png", "Resource/UI/pause_title_menu.png" };
		for (int i = 0; i < kPauseItemCount; ++i) {
			pauseItems_[i] = CreateLabel(assetFactory, itemPaths[i]);
			PlaceCentered(*pauseItems_[i], panelTop + kPauseItemsTop + kPauseItemSpacing * static_cast<float>(i));
		}
		const float itemHeight = pauseItems_[0]->GetSize().y;
		pauseHighlight_ = Shooter::CreateColorBox(assetFactory, panelLeft + kPauseHighlightMargin, 0.0f, kPausePanelWidth - kPauseHighlightMargin * 2.0f, itemHeight, Vector4{ 1.0f, 0.8f, 0.25f, 0.3f });
		pauseHint_ = CreateLabel(assetFactory, "Resource/UI/pause_hint.png");
		PlaceCentered(*pauseHint_, panelTop + kPausePanelHeight - kPauseHintBottom - pauseHint_->GetSize().y);
		pauseHint_->SetColor(Vector4{ 0.7f, 0.72f, 0.8f, 1.0f });
		UpdatePauseMenu();
	}

	// フェーズ: 最初のフェーズから始める。ゲージは、フェーズの数ぶん作る
	phases_.Start();
	RebuildPhaseHud(static_cast<int>(params->flow.phases.size()));
	UpdatePhaseHud();

	// フェーズの開始の文字と、カウントの画像（Resource/UI に、作ってある）。最初のフェーズの文字は、明るくなってから出す
	phaseLabel_ = CreateAnnounceSprite(assetFactory, "Resource/UI/phase_label.png");
	for (int n = 1; n <= 9; ++n) {
		phaseDigits_.push_back(CreateAnnounceSprite(assetFactory, "Resource/UI/phase_digit_" + std::to_string(n) + ".png"));
	}
	for (int n = 1; n <= Shooter::Config::kPhaseCountdownFrom; ++n) {
		countDigits_.push_back(CreateAnnounceSprite(assetFactory, "Resource/UI/count_" + std::to_string(n) + ".png"));
	}
	bannerPhase_ = 0;
	bannerTimer_ = -(Shooter::Config::kFadeInTime + Shooter::Config::kPhaseBannerFirstDelay);
	UpdatePhaseAnnounce(0.0f);

	// チュートリアル: 説明の表示を作り、最初の段階（移動）から始める
	if (IsTutorial()) {
		tutorialOverlay_.Initialize(assetFactory);
		tutorial_.Start();
		countedKills_ = 0;
		tutorialOverlay_.Update(tutorial_);
	}

	// 斜めから見るので、光は、手前上から奥へ向かう向きにして、箱の側面にも陰影が出るようにする
	framework->GetObject3dCommon()->GetLight().GetDirectionalLight()->direction = Normalize(Vector3{ -0.4f, -1.0f, 0.6f });

	SetupCamera();

	// ゲームの流れ: 新しいプレイの開始（直近の結果を消し、ベストは残す）。暗転から明るくしながら始める
	Shooter::GameSession::Get().BeginPlay();
	// BGM: 始めるたびに、最初から（やり直したときも、同じ曲を最初に戻す）
	Shooter::GameAudio::Get().PlayBgm(IsTutorial() ? Shooter::BgmId::kTutorial : Shooter::BgmId::kGame, true);
	fade_.Initialize(assetFactory);
}

void GameScene::SetupCamera() {
	CameraManager* cameraMgr = GetFramework()->GetCameraManager();
	Camera* camera = cameraMgr->GetCamera();
	CameraController* controller = cameraMgr->GetController();

	savedProjection_ = camera->GetProjectionType();
	savedOrthoHeight_ = camera->GetOrthoHeight();
	savedTranslate_ = camera->GetTranslate();
	camera->SetProjectionType(ProjectionType::kOrthographic);
	camera->GetOrthoHeight() = Shooter::Config::kCameraOrthoHeight;

	controller->GetPitch() = Shooter::Config::kCameraPitch;
	controller->GetYaw() = 0.0f;
	controller->GetDistance() = Shooter::Config::kCameraDistance;
	controller->GetFollowSpeed() = Shooter::Config::kCameraFollowSpeed;
	controller->GetOffset() = Vector3{ 0.0f, 0.0f, 0.0f };
	UpdateCameraBounds();

	controller->SetTarget(&player_.GetPosition());
	controller->SetEnabled(true);
	controller->Snap();
}

void GameScene::UpdateCameraBounds() {
	CameraController* controller = GetFramework()->GetCameraManager()->GetController();
	// カメラが追従する範囲: 画面がアリーナの外（壁の向こう）を映しすぎないよう、見える範囲の分だけ、内側に絞る
	const float aspect = static_cast<float>(WinApp::kClientWidth) / static_cast<float>(WinApp::kClientHeight);
	const float viewHalfWidth = Shooter::Config::kCameraOrthoHeight * aspect * 0.5f;
	const float viewHalfDepth = Shooter::Config::kCameraOrthoHeight * 0.5f / std::sin(Shooter::Config::kCameraPitch); // 斜めなので、地面上では縦に伸びる
	const Vector2 half = arena_.GetHalfExtent();
	const float boundX = (std::max)(0.0f, half.x + Shooter::Config::kWallThickness - viewHalfWidth); // 壁の厚み分まで映す
	const float boundZ = (std::max)(0.0f, half.y + Shooter::Config::kWallThickness - viewHalfDepth);
	controller->SetBounds(Vector2{ -boundX, -boundZ }, Vector2{ boundX, boundZ });
}

void GameScene::ApplyArenaSize() {
	appliedArena_ = Params().arena;
	arena_.Resize(Params().arena);
	// 狭くした場合に、壁の外へ取り残されないよう、内側へ戻す。敵と弾は、消す（壁の外にいるかもしれないので）
	player_.Teleport(arena_.ClampInside(player_.GetPosition(), Shooter::Config::kPlayerRadius + 0.1f));
	enemies_.DestroyAll(feedback_);
	bullets_.Clear();
	UpdateCameraBounds();
}

void GameScene::UpdatePhases(float deltaTime) {
	if (player_.IsDead()) {
		return; // 倒れたら、フェーズは止める（倒れたあとに、クリアにならないように）
	}
	HandlePhaseResult(phases_.Update(deltaTime, Params().flow));
}

void GameScene::HandlePhaseResult(const Shooter::PhaseUpdateResult& result) {
	if (result.phaseEnded) {
		// フェーズを生き残った: 残っている敵と、砲台の弾を、まとめて消して、一息つける。最後のフェーズなら、クリア
		enemies_.DestroyAll(feedback_);
		enemyShots_.DestroyAll(feedback_);
		const Vector3 chest = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kPlayerChestHeight, 0.0f };
		feedback_.Push(Shooter::FeedbackType::kPhaseCleared, chest, Vector3{ 0.0f, 0.0f, 0.0f }, phases_.GetClearedCount());
		StartFlash(result.cleared ? Vector4{ 1.0f, 0.85f, 0.3f, 0.75f } : Vector4{ 1.0f, 0.9f, 0.5f, 0.45f });
	}
	if (result.phaseStarted) {
		StartFlash(Vector4{ 1.0f, 1.0f, 1.0f, 0.25f }); // 次のフェーズの始まり（控えめに）
		// 「PHASE 2」のように、始まったフェーズの番号を出す
		bannerPhase_ = phases_.GetPhaseIndex();
		bannerTimer_ = 0.0f;
	}
}

void GameScene::StartFlash(const Vector4& color) {
	flashColor_ = color;
	flashTimer_ = Shooter::Config::kPhaseFlashTime;
}

void GameScene::RebuildPhaseHud(int phaseCount) {
	AssetFactory* assetFactory = GetFramework()->GetAssetFactory();
	phaseBacks_.clear();
	phaseFills_.clear();
	const float gap = Shooter::Config::kPhaseBarGap;
	const float border = Shooter::Config::kPhaseBarBorder;
	const float height = Shooter::Config::kPhaseBarHeight;
	const float segmentWidth = (Shooter::Config::kPhaseBarWidth - gap * static_cast<float>(phaseCount - 1)) / static_cast<float>((std::max)(phaseCount, 1));
	const float left = (static_cast<float>(WinApp::kClientWidth) - Shooter::Config::kPhaseBarWidth) * 0.5f;
	for (int i = 0; i < phaseCount; ++i) {
		const float x = left + static_cast<float>(i) * (segmentWidth + gap);
		phaseBacks_.push_back(Shooter::CreateColorBox(assetFactory, x, Shooter::Config::kPhaseBarTop, segmentWidth, height, Vector4{ 0.0f, 0.0f, 0.0f, 0.6f }));
		phaseFills_.push_back(Shooter::CreateColorBox(assetFactory, x + border, Shooter::Config::kPhaseBarTop + border, 0.0f, height - border * 2.0f, Vector4{ 1.0f, 1.0f, 1.0f, 1.0f }));
	}
}

void GameScene::UpdatePhaseHud() {
	const Shooter::PhaseFlowParams& flow = Params().flow;
	const int phaseCount = static_cast<int>(flow.phases.size());
	if (static_cast<int>(phaseBacks_.size()) != phaseCount) {
		RebuildPhaseHud(phaseCount); // 調整の画面で、フェーズの数が変わった
	}
	if (phaseBacks_.empty()) {
		return;
	}
	const float border = Shooter::Config::kPhaseBarBorder;
	const Vector2 backSize = phaseBacks_[0]->GetSize();
	const float fullWidth = backSize.x - border * 2.0f;
	const float fillHeight = backSize.y - border * 2.0f;
	const int current = phases_.GetPhaseIndex();
	const bool inBreak = phases_.GetStage() == Shooter::PhaseStage::kBreak;
	const float pulse = 0.5f + 0.5f * std::sin(hudTime_ * 10.0f);

	for (int i = 0; i < phaseCount; ++i) {
		float ratio = 0.0f;
		Vector4 fillColor = { 0.85f, 0.92f, 1.0f, 1.0f };   // 戦闘中のフェーズ: 白に近い青
		Vector4 backColor = { 0.0f, 0.0f, 0.0f, 0.6f };
		if (i < phases_.GetClearedCount()) {
			ratio = 1.0f;
			fillColor = { 1.0f, 0.8f, 0.25f, 1.0f };         // 生き残ったフェーズ: 金色
		} else if (i == current && phases_.IsBattle()) {
			ratio = phases_.GetPhaseProgress(flow);
		} else if (inBreak && i == current + 1) {
			backColor = { 1.0f, 1.0f, 1.0f, 0.15f + 0.35f * pulse }; // 次に始まるフェーズ: 枠が点滅する
		}
		phaseBacks_[static_cast<size_t>(i)]->SetColor(backColor);
		phaseFills_[static_cast<size_t>(i)]->SetSize(Vector2{ fullWidth * ratio, fillHeight });
		phaseFills_[static_cast<size_t>(i)]->SetColor(fillColor);
	}
}

void GameScene::UpdatePhaseAnnounce(float deltaTime) {
	if (IsTutorial()) {
		bannerView_ = Shooter::BannerView{};
		countView_ = Shooter::CountdownView{};
		return; // チュートリアルには、フェーズがない
	}
	// 開始の文字: 小さく出て、弾みながら広がり、しばらく見せて、広がりながら消える
	bannerTimer_ += deltaTime;
	bannerView_ = Shooter::EvaluatePhaseBanner(bannerTimer_);
	if (bannerView_.visible && !phaseDigits_.empty()) {
		// 「PHASE」と番号を、横に並べた全体の中心を基準に、まとめて拡大・縮小する
		AnnounceSprite& digit = phaseDigits_[static_cast<size_t>((std::clamp)(bannerPhase_, 0, static_cast<int>(phaseDigits_.size()) - 1))];
		const float labelWidth = phaseLabel_.baseSize.x;
		const float digitWidth = digit.baseSize.x;
		const float totalWidth = labelWidth + Shooter::Config::kPhaseBannerDigitGap + digitWidth;
		const float centerX = static_cast<float>(WinApp::kClientWidth) * 0.5f;
		const float centerY = Shooter::Config::kPhaseBannerCenterY;
		const float scale = bannerView_.scale;
		PlaceAnnounceSprite(phaseLabel_, Vector2{ centerX + (-totalWidth * 0.5f + labelWidth * 0.5f) * scale, centerY }, scale, bannerView_.alpha);
		PlaceAnnounceSprite(digit, Vector2{ centerX + (totalWidth * 0.5f - digitWidth * 0.5f) * scale, centerY }, scale, bannerView_.alpha);
	}

	// カウント: 戦闘が終わる3秒前から、3・2・1 と数える（倒れている間は、フェーズが止まるので、出さない）
	countView_ = player_.IsDead()
		? Shooter::CountdownView{}
		: Shooter::EvaluateCountdown(phases_.GetBattleTimeLeft(Params().flow), Shooter::Config::kPhaseCountdownFrom);
	if (countView_.number > 0 && countView_.number <= static_cast<int>(countDigits_.size())) {
		const Vector2 center = { static_cast<float>(WinApp::kClientWidth) * 0.5f, Shooter::Config::kPhaseCountCenterY };
		PlaceAnnounceSprite(countDigits_[static_cast<size_t>(countView_.number - 1)], center, countView_.scale, countView_.alpha);
	}
}

void GameScene::DrawPhaseAnnounce() {
	if (bannerView_.visible && !phaseDigits_.empty()) {
		phaseLabel_.sprite->Draw();
		phaseDigits_[static_cast<size_t>((std::clamp)(bannerPhase_, 0, static_cast<int>(phaseDigits_.size()) - 1))].sprite->Draw();
	}
	if (countView_.number > 0 && countView_.number <= static_cast<int>(countDigits_.size())) {
		countDigits_[static_cast<size_t>(countView_.number - 1)].sprite->Draw();
	}
}

void GameScene::UpdateTutorial(float deltaTime, const Shooter::TutorialInput& input) {
	HandleTutorialResult(tutorial_.Update(deltaTime, input));
	tutorialOverlay_.Update(tutorial_);
}

void GameScene::HandleTutorialResult(const Shooter::TutorialUpdateResult& result) {
	if (result.stepCompleted && Shooter::TutorialDirector::ShowsAchievement(tutorial_.GetStep())) {
		// 達成: 音と、控えめな緑の光で知らせる（「OK!」は、表示が出す）。反射で強化の説明は、知らせずに次へ進む
		Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kPhaseClear);
		StartFlash(Vector4{ 0.4f, 1.0f, 0.55f, 0.2f });
	}
	if (result.stepStarted && tutorial_.GetStep() == Shooter::TutorialStep::kDefeat) {
		SpawnTutorialTargets();
	}
	if (result.finished && !leaving_) {
		LeaveTo("Game"); // すべて終えたら、ゲーム本体へ
	}
}

void GameScene::SpawnTutorialTargets() {
	// 3体を、三角に離して置く（自機の近くでも、触れてダメージを受けることはない）
	const Shooter::ArenaParams& arena = Params().arena;
	const Vector3 positions[Shooter::TutorialDirector::kEnemiesRequired] = {
		Vector3{ -arena.halfWidth * 0.55f, 0.0f, arena.halfDepth * 0.5f },
		Vector3{ arena.halfWidth * 0.55f, 0.0f, arena.halfDepth * 0.5f },
		Vector3{ 0.0f, 0.0f, -arena.halfDepth * 0.55f },
	};
	for (const Vector3& position : positions) {
		enemies_.SpawnAt(Shooter::EnemyKind::kChaser, position, Params().enemy.hp, true);
	}
}

void GameScene::FinishPlay(bool cleared) {
	Shooter::GameResult result;
	result.kills = enemies_.GetKillCount();
	result.survivalTime = survivalTime_;
	result.cleared = cleared;
	result.phasesCleared = phases_.GetClearedCount();
	result.phaseCount = static_cast<int>(Params().flow.phases.size());
	Shooter::GameSession::Get().Record(result); // 結果の画面が読む結果を、ここで確定する
	LeaveTo(cleared ? "Clear" : "GameOver");
}

void GameScene::LeaveTo(const char* sceneName) {
	leaving_ = true;
	nextScene_ = sceneName;
	fade_.StartFadeOut();
}

void GameScene::UpdatePause(float deltaTime) {
#ifdef USE_IMGUI
	if (ImGui::GetIO().WantTextInput) {
		return; // 調整の画面で、数値を打ち込んでいる間は、キー操作をメニューに渡さない（Esc で入力をやめたら、ポーズまで閉じないように）
	}
#endif
	Input* input = GetFramework()->GetInput();

	if (!paused_) {
		// 開けるのは、遊んでいる間だけ（倒れた・クリアした・次の画面へ移る途中は、開かない）
		const bool canPause = !leaving_ && !player_.IsDead() && !phases_.IsCleared();
		if (canPause && Shooter::IsPausePressed(input)) {
			paused_ = true;
			pauseCursor_.Reset(kPauseResume); // 開くたびに、一番上（Resume）から
			pauseTime_ = 0.0f;
			Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kConfirm);
		}
		return;
	}

	if (leaving_) {
		return; // Retry・Title を選んで、暗転している間は、操作しない
	}
	pauseTime_ += deltaTime;
	if (Shooter::IsPausePressed(input)) {
		paused_ = false; // 開いたときと同じ操作で、閉じる（Resume と同じ）
		Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kConfirm);
		return;
	}
	if (pauseCursor_.Update(Shooter::ReadMenuNav(input), deltaTime)) {
		Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kCursor);
	}
	if (Shooter::IsMenuConfirmPressed(input)) {
		Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kConfirm);
		switch (pauseCursor_.GetIndex()) {
		case kPauseResume:
			paused_ = false;
			break;
		case kPauseRetry:
			// ゲーム: 最初からやり直す（結果は記録しない。途中でやめたプレイなので）。
			// チュートリアル: SKIP。チュートリアルを飛ばして、ゲームへ
			LeaveTo(IsTutorial() ? "Game" : GetSceneName());
			break;
		case kPauseTitle:
			LeaveTo("Title");
			break;
		default:
			break;
		}
	}
}

void GameScene::UpdatePauseMenu() {
	const int selected = pauseCursor_.GetIndex();
	// 選んでいる項目: 金色の文字と、脈打つ帯。それ以外: 灰色の文字
	const float pulse = 0.5f + 0.5f * std::sin(pauseTime_ * 6.0f);
	for (int i = 0; i < kPauseItemCount; ++i) {
		pauseItems_[i]->SetColor(i == selected ? Vector4{ 1.0f, 0.9f, 0.45f, 1.0f } : Vector4{ 0.55f, 0.57f, 0.65f, 1.0f });
	}
	const Vector2& itemPosition = pauseItems_[selected]->GetPosition();
	const Vector2& highlightPosition = pauseHighlight_->GetPosition();
	pauseHighlight_->SetPosition(Vector2{ highlightPosition.x, itemPosition.y });
	pauseHighlight_->SetColor(Vector4{ 1.0f, 0.8f, 0.25f, 0.18f + 0.17f * pulse });
}

void GameScene::GetScreenBasis(Vector2* outRight, Vector2* outUp) const {
	// 画面の右・上が、地面上でどちらを向いているか（デバッグカメラではなく、ゲームのカメラ基準）
	const Matrix4x4& rotation = GetFramework()->GetCameraManager()->GetCamera()->GetRotateMatrix();
	*outRight = Shooter::ToGroundDirection(Vector3{ rotation.m[0][0], rotation.m[0][1], rotation.m[0][2] });
	*outUp = Shooter::ToGroundDirection(Vector3{ rotation.m[1][0], rotation.m[1][1], rotation.m[1][2] });
}

Vector3 GameScene::ReadMoveDirection(const Vector2& screenRight, const Vector2& screenUp) const {
	Input* input = GetFramework()->GetInput();
	const Keyboard& keyboard = input->GetKeyboard();

	Shooter::MoveInput move;
	move.left = keyboard.PushKey(DIK_A) || keyboard.PushKey(DIK_LEFT);
	move.right = keyboard.PushKey(DIK_D) || keyboard.PushKey(DIK_RIGHT);
	move.up = keyboard.PushKey(DIK_W) || keyboard.PushKey(DIK_UP);
	move.down = keyboard.PushKey(DIK_S) || keyboard.PushKey(DIK_DOWN);

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		move.stick = input->GetGamepad(padIndex).GetLeftStick();
	}

	return Shooter::MoveInputToWorld(Shooter::CombineMoveInput(move), screenRight, screenUp);
}

void GameScene::UpdateAim(const Vector2& screenRight, const Vector2& screenUp) {
	Framework* framework = GetFramework();
	Input* input = framework->GetInput();
	const Mouse& mouse = input->GetMouse();
	const Camera* camera = framework->GetCameraManager()->GetCamera();

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	const Vector2 rightStick = padIndex >= 0 ? input->GetGamepad(padIndex).GetRightStick() : Vector2{ 0.0f, 0.0f };
	const bool stickActive = Shooter::IsStickActive(rightStick, Shooter::Config::kAimStickThreshold);
	const bool mouseActive = mouse.GetDeltaX() != 0 || mouse.GetDeltaY() != 0 || mouse.PushButton(MouseButton::kLeft);

	aimSource_ = Shooter::ChooseAimSource(aimSource_, mouseActive, stickActive);

	const Vector3& playerPosition = player_.GetPosition();

	if (aimSource_ == Shooter::AimSource::kMouse) {
		// マウス: カーソルを通る視線と、弾の高さの水平面との交点を狙う
		aiming_ = true;
		Vector3 point;
		if (mouse.IsInsideWindow() && camera->ScreenToWorldOnPlane(mouse.GetPosition(), Shooter::Config::kBulletHeight, &point)) {
			aimDirection_ = Shooter::AimDirectionFromPoint(playerPosition, point, aimDirection_);
			aimPoint_ = point;
		}
		// カーソルが画面の外にある間は、直近の向きのまま狙う
	} else if (stickActive) {
		// ゲームパッド: 右スティックを倒した向きへ（画面基準 → カメラの向きに合わせる）
		aiming_ = true;
		const Vector3 world = Shooter::MoveInputToWorld(rightStick, screenRight, screenUp);
		aimDirection_ = Normalize(world);
	} else {
		aiming_ = false; // スティックを離している間は、狙っていない（直近の向きは覚えておく）
	}
}

void GameScene::UpdateHud(float deltaTime) {
	AssetFactory* assetFactory = GetFramework()->GetAssetFactory();

	// 残機のハート: 残機の最大の数だけ並べる（調整の画面で数を変えたら、並べ直す）
	const Shooter::Health& health = player_.GetHealth();
	const int heartCount = (std::min)(health.maxHp, Shooter::Config::kHeartMaxShown);
	if (static_cast<int>(heartsFull_.size()) != heartCount) {
		heartsFull_.clear();
		heartsEmpty_.clear();
		for (int i = 0; i < heartCount; ++i) {
			heartsFull_.push_back(CreateHeart(assetFactory, "Resource/UI/heart_full.png"));
			heartsEmpty_.push_back(CreateHeart(assetFactory, "Resource/UI/heart_empty.png"));
			heartsFull_.back()->SetPosition(HeartPosition(i));
			heartsFull_.back()->SetColor(kHeartFullColor);
			heartsEmpty_.back()->SetPosition(HeartPosition(i));
			heartsEmpty_.back()->SetColor(kHeartEmptyColor);
		}
	}
	// 残機が減ったら、失ったハートが、ふくらみながら消える
	if (shownLives_ >= 0 && health.hp < shownLives_) {
		heartPopIndex_ = (std::min)(health.hp, heartCount - 1);
		heartPopTimer_ = Shooter::Config::kHeartPopTime;
	}
	shownLives_ = health.hp;
	heartPopTimer_ = (std::max)(0.0f, heartPopTimer_ - deltaTime);
	{
		const float progress = 1.0f - heartPopTimer_ / Shooter::Config::kHeartPopTime; // 0 → 1
		const float size = Shooter::Config::kHeartSize * (1.0f + 0.9f * progress);
		const Vector2 base = HeartPosition((std::max)(heartPopIndex_, 0));
		const float offset = (size - Shooter::Config::kHeartSize) * 0.5f; // ハートの中心を保ったまま、ふくらむ
		heartPop_->SetSize(Vector2{ size, size });
		heartPop_->SetPosition(Vector2{ base.x - offset, base.y - offset });
		heartPop_->SetColor(Vector4{ 1.0f, 0.6f, 0.8f, 1.0f - progress });
	}
	// 残機が最後の1つのときは、そのハートが鼓動する（危ないことを知らせる）
	for (int i = 0; i < heartCount; ++i) {
		const bool lastOne = health.hp == 1 && i == 0;
		const float beat = lastOne ? 1.0f + 0.15f * (0.5f + 0.5f * std::sin(hudTime_ * 9.0f)) : 1.0f;
		const float size = Shooter::Config::kHeartSize * beat;
		const float offset = (size - Shooter::Config::kHeartSize) * 0.5f;
		const Vector2 base = HeartPosition(i);
		heartsFull_[static_cast<size_t>(i)]->SetSize(Vector2{ size, size });
		heartsFull_[static_cast<size_t>(i)]->SetPosition(Vector2{ base.x - offset, base.y - offset });
	}

	// 弾の残数: 同時に飛べる数だけ丸を並べ（調整の画面で数を変えたら、並べ直す）、撃てる数だけ、塗りつぶした黄色の丸。
	// 残りは輪で、止まって回収待ちの弾があれば、橙に点滅する（回収を促す）
	const int ammoCount = (std::min)(Params().shot.maxBullets, Shooter::Config::kAmmoMaxShown);
	if (static_cast<int>(ammoFull_.size()) != ammoCount) {
		ammoFull_.clear();
		ammoEmpty_.clear();
		const Vector2 iconSize = { Shooter::Config::kAmmoIconSize, Shooter::Config::kAmmoIconSize };
		for (int i = 0; i < ammoCount; ++i) {
			ammoFull_.push_back(assetFactory->CreateSprite(assetFactory->LoadTexture("Resource/UI/ammo_full.png")));
			ammoEmpty_.push_back(assetFactory->CreateSprite(assetFactory->LoadTexture("Resource/UI/ammo_empty.png")));
			for (Sprite* icon : { ammoFull_.back().get(), ammoEmpty_.back().get() }) {
				icon->SetSize(iconSize);
				icon->SetPosition(AmmoPosition(i));
			}
		}
	}
	const float blink = 0.5f + 0.5f * std::sin(hudTime_ * 8.0f);
	const Vector4 outColor = bullets_.HasRestingBullets()
		? Vector4{ kAmmoRestingColor.x, kAmmoRestingColor.y, kAmmoRestingColor.z, 0.35f + 0.65f * blink }
		: kAmmoOutColor;
	for (int i = 0; i < ammoCount; ++i) {
		ammoFull_[static_cast<size_t>(i)]->SetColor(kAmmoReadyColor);
		ammoEmpty_[static_cast<size_t>(i)]->SetColor(outColor);
	}
}

bool GameScene::IsFireHeld() const {
	Input* input = GetFramework()->GetInput();
	bool pressed = input->GetMouse().PushButton(MouseButton::kLeft);
#ifdef USE_IMGUI
	if (ImGui::GetIO().WantCaptureMouse) {
		pressed = false; // ImGui のウィンドウをクリックしたときは、撃たない
	}
#endif

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		// 右スティックは、狙う向きを決めるだけで、倒しても撃たない（撃つのは RT）
		pressed = pressed || input->GetGamepad(padIndex).PushRightTrigger();
	}
	return pressed;
}

bool GameScene::IsRecallPressed() const {
	Input* input = GetFramework()->GetInput();
	bool pressed = input->GetKeyboard().TriggerKey(DIK_SPACE);

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		pressed = pressed || input->GetGamepad(padIndex).TriggerButton(GamepadButton::kA);
	}
	return pressed;
}

void GameScene::Update() {
	Framework* framework = GetFramework();
	const float deltaTime = framework->GetDeltaTime();

	// 調整の画面（アプリが、どのシーンでも出す）で、アリーナの広さが変わったら、壁を並べ直す。ほかの値は、毎フレーム読むので、すぐに効く
	if (Params().arena.halfWidth != appliedArena_.halfWidth || Params().arena.halfDepth != appliedArena_.halfDepth) {
		ApplyArenaSize();
	}

#ifdef USE_IMGUI
	CameraManager* cameraMgr = framework->GetCameraManager();
	const Shooter::GameParams& params = Params();

	ImGui::Begin("Shooter");
	ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
	ImGui::Text("Move: WASD / Arrow keys / Left stick");
	ImGui::Text("Aim: Mouse / Right stick   Fire: Left click / RT   Recall: Space / A");
	ImGui::Text("Aim source: %s   Bullets: %d", aimSource_ == Shooter::AimSource::kMouse ? "Mouse" : "Gamepad", static_cast<int>(bullets_.GetActiveCount()));
	ImGui::Text("Lives: %d / %d   Kills: %d   Time: %.1f", player_.GetHealth().hp, player_.GetHealth().maxHp, enemies_.GetKillCount(), survivalTime_);
	if (player_.IsDead()) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "DEAD - going to Game Over (Enter / Click / Start / A to skip)");
	}
	if (paused_) {
		ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.4f, 1.0f), "PAUSED (Esc / Menu to resume)");
	}
	{
		const char* stageNames[] = { "Battle", "Break", "Cleared" };
		ImGui::Text("Phase: %d / %d  %s  %.1f s", phases_.GetPhaseIndex() + 1, static_cast<int>(params.flow.phases.size()),
			stageNames[static_cast<int>(phases_.GetStage())], phases_.GetStageElapsed());
		if (ImGui::Button("Skip Phase")) {
			HandlePhaseResult(phases_.SkipBattle(params.flow));
		}
		ImGui::SameLine();
		if (ImGui::Button("Restart")) {
			ChangeScene(GetSceneName());
		}
	}
	if (IsTutorial()) {
		ImGui::Text("Tutorial: step %d / %d  progress %.2f", tutorial_.GetStepIndex() + 1, Shooter::kTutorialStepCount, tutorial_.GetProgress());
		if (ImGui::Button("Complete Step")) {
			HandleTutorialResult(tutorial_.CompleteStep());
		}
	}
	ImGui::Text("Enemies: %d", static_cast<int>(enemies_.GetActiveCount()));
	bool spawning = enemies_.IsSpawningEnabled();
	if (ImGui::Checkbox("Spawn Enemies", &spawning)) {
		enemies_.SetSpawningEnabled(spawning);
	}
	if (ImGui::Button("Clear Enemies")) {
		enemies_.DestroyAll(feedback_);
		enemyShots_.DestroyAll(feedback_);
	}
	ImGui::Text("Enemy shots: %d", static_cast<int>(enemyShots_.GetActiveCount()));
	{
		// 敵の種類ごとに、自機の前に1体出す（見た目・強さの確認用）
		const Vector3 front = player_.GetPosition() + Vector3{ std::sin(player_.GetYaw()), 0.0f, std::cos(player_.GetYaw()) } * 4.0f;
		if (ImGui::Button("Spawn Chaser")) {
			enemies_.SpawnAt(Shooter::EnemyKind::kChaser, front, params.enemy.hp);
		}
		ImGui::SameLine();
		if (ImGui::Button("Spawn Turret")) {
			enemies_.SpawnAt(Shooter::EnemyKind::kTurret, front, params.enemy.turretHp);
		}
		ImGui::SameLine();
		if (ImGui::Button("Spawn Brute")) {
			enemies_.SpawnAt(Shooter::EnemyKind::kBrute, front, params.enemy.bruteHp);
		}
	}
	ImGui::Checkbox("Show Colliders", &showColliders_);
	if (ImGui::Button("Open Demo Scene")) {
		ChangeScene("Demo");
	}
	ImGui::Separator();
	cameraMgr->DrawImGui();
	cameraMgr->GetController()->DrawImGui(); // 見下ろす角度・距離・追従の速さを、動かしながら調整できる
	ImGui::End();
#endif

	// ポーズ: 開閉と、メニューの操作。開いている間は、ゲームの時間を止める（調整の画面は、そのまま使える）
	// （閉じたフレームも、ゲームは進めない: メニューの決定の Space が、射撃にも効いてしまわないように）
	const bool wasPaused = paused_;
	UpdatePause(deltaTime);
	if (!paused_ && !wasPaused) {
		UpdateGameplay(deltaTime);
	} else {
		UpdatePhaseHud(); // 止まっている間に、調整の画面でフェーズの数を変えても、ゲージが合うように
	}
	UpdatePauseMenu();

	fade_.Update(deltaTime);
	if (leaving_ && fade_.IsFadeOutFinished()) {
		ChangeScene(nextScene_);
	}

	// 演出と効果音: このフレームに起きた出来事を、まとめて処理する。そのあと、パーティクルを進める（カメラが動いたあとに）
	for (const Shooter::FeedbackEvent& event : feedback_.GetEvents()) {
		if (event.type == Shooter::FeedbackType::kBulletBounced || event.type == Shooter::FeedbackType::kBulletHitWall ||
			event.type == Shooter::FeedbackType::kEnemyShotBounced) {
			arena_.FlashNear(event.position); // 弾が当たった壁の線が、白く光る
		}
		const Shooter::SeId se = Shooter::GetFeedbackSpec(event.type).se;
		if (se != Shooter::SeId::kNone) {
			Shooter::GameAudio::Get().PlaySe(se);
		}
		effects_.Handle(event);
	}
	feedback_.Clear();
	if (!paused_) {
		effects_.Update(framework, deltaTime);
	}

	if (showColliders_) {
		DebugDraw* debugDraw = framework->GetDebugDraw();
		arena_.DrawDebug(*debugDraw);
		player_.DrawDebug(*debugDraw);
		bullets_.DrawDebug(*debugDraw);
		enemies_.DrawDebug(*debugDraw);
		enemyShots_.DrawDebug(*debugDraw);
		if (reticle_.IsVisible() && aimSource_ == Shooter::AimSource::kMouse) {
			// 自機から、マウスのカーソルが指す位置までの線（照準は、この線の上の、一定の距離に出る）
			const Vector3 from = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f };
			debugDraw->Line(from, aimPoint_, Vector4{ 1.0f, 0.4f, 0.3f, 0.6f });
		}
	}
}

void GameScene::UpdateGameplay(float deltaTime) {
	Framework* framework = GetFramework();
	CameraManager* cameraMgr = framework->GetCameraManager();
	const Shooter::GameParams& params = Params();

	Vector2 screenRight, screenUp;
	GetScreenBasis(&screenRight, &screenUp);

	// 照準 → 自機の移動と向き → 発射 の順（照準は、直前のカメラの位置で決まる）
	UpdateAim(screenRight, screenUp);
	const Vector3 moveDirection = ReadMoveDirection(screenRight, screenUp);
	player_.Update(deltaTime, moveDirection, aiming_ ? aimDirection_ : Vector3{ 0.0f, 0.0f, 0.0f }, arena_);
	Shooter::TutorialInput tutorialInput; // チュートリアルに渡す、このフレームの行動
	tutorialInput.moving = !player_.IsDead() && Length(moveDirection) > 0.1f;

	// 回収ボタン（押した瞬間）: 外へ飛んでいる弾・止まっている弾を、呼び戻す。
	// 射撃ボタン（押している間）: 弾が手元にあれば、撃つ（前に撃ってから fireInterval 経っていれば。押し続けると、間隔ごとに連射）。
	// 倒れている間は、どちらもできない（飛んでいる弾は、そのまま）
	const Vector3 recallTarget = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f };
	fireCooldown_ = (std::max)(0.0f, fireCooldown_ - deltaTime);
	if (!player_.IsDead()) {
		if (IsRecallPressed() && bullets_.HasOutgoingBullets()) {
			bullets_.Recall(recallTarget, feedback_);
			++tutorialInput.recalls;
		}
		// （チュートリアルの移動の段階では、撃てない）
		const bool fireAllowed = !IsTutorial() || tutorial_.CanFire();
		if (fireAllowed && IsFireHeld() && fireCooldown_ <= 0.0f && bullets_.GetAvailableShots() > 0) {
			// 撃つ向き: 狙っていればその向き。ゲームパッドで右スティックを離していれば、自機が向いている向き
			const Vector3 fireDirection = aiming_ ? aimDirection_ : Vector3{ std::sin(player_.GetYaw()), 0.0f, std::cos(player_.GetYaw()) };
			// 弾は、自機の位置から、少し前に出た高さ（弾の高さ）で発射する
			// 壁に接して撃ったときは、壁の手前から撃つ（壁にめり込んだ弾が、その場で止まらないように）
			const Vector3 center = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f };
			const std::array<AABB, 4>& walls = arena_.GetWalls();
			const Vector3 muzzle = Shooter::ResolveMuzzlePosition(center, center + fireDirection * Shooter::Config::kMuzzleDistance,
				params.shot.bulletRadius, walls.data(), walls.size());
			if (bullets_.Fire(muzzle, fireDirection, feedback_)) {
				fireCooldown_ = params.shot.fireInterval;
				++tutorialInput.shotsFired;
			}
		}
	}
	// フェーズ: 時間を進める（フェーズを越えたら、敵を一掃する）。敵は、戦闘中だけ出てくる。
	// チュートリアルでは、フェーズは進まず、敵は自然には出てこない（的は、チュートリアルが出す）
	if (!IsTutorial()) {
		UpdatePhases(deltaTime);
	}

	// 戦闘: 敵が動いてから、弾の命中を調べる（最新の敵の位置に対して）。そのあと、敵が自機に触れていたらダメージ
	enemies_.Update(deltaTime, player_.GetPosition(), Shooter::Config::kPlayerRadius, arena_, phases_.GetCurrentPhase(params.flow), !IsTutorial() && phases_.IsBattle());
	bullets_.Update(deltaTime, arena_.GetWalls(), enemies_, feedback_, recallTarget);

	// 砲台の弾: このフレームに撃った弾を出し、飛ばす。自機に当たったら、ダメージ（倒れている・無敵の間・クリアのあとは、すり抜ける）
	for (const Vector3& turret : enemies_.GetChargeStarts()) {
		feedback_.Push(Shooter::FeedbackType::kEnemyCharging, turret);
	}
	for (const Shooter::EnemyShotRequest& request : enemies_.GetShotRequests()) {
		enemyShots_.Fire(request, feedback_);
	}
	const bool playerHittable = !player_.IsDead() && !player_.IsInvulnerable() && !phases_.IsCleared();
	if (enemyShots_.Update(deltaTime, arena_.GetWalls(), player_.GetCapsule(), playerHittable, feedback_)) {
		if (player_.TakeDamage(params.enemy.turretShotDamage)) {
			const Vector3 chest = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kPlayerChestHeight, 0.0f };
			feedback_.Push(player_.IsDead() ? Shooter::FeedbackType::kPlayerDied : Shooter::FeedbackType::kPlayerHit, chest);
		}
	}

	// チュートリアル: このフレームの行動（移動・射撃・回収・撃破）で、進める
	if (IsTutorial()) {
		tutorialInput.enemiesDefeated = enemies_.GetKillCount() - countedKills_;
		countedKills_ = enemies_.GetKillCount();
		UpdateTutorial(deltaTime, tutorialInput);
	}

	// 自機の武器の見た目: 受け口の玉は、撃てる数だけ光る。レールとエンジンの光は、弾の状態
	// （戻ってくる途中 > 回収待ち > 撃てる > 空 の順に、優先して見せる）
	Shooter::WeaponLight weaponLight = Shooter::WeaponLight::kEmpty;
	if (bullets_.HasReturningBullets()) {
		weaponLight = Shooter::WeaponLight::kReturning;
	} else if (bullets_.HasRestingBullets()) {
		weaponLight = Shooter::WeaponLight::kResting;
	} else if (bullets_.GetAvailableShots() > 0) {
		weaponLight = Shooter::WeaponLight::kReady;
	}
	player_.SetWeaponState(bullets_.GetAvailableShots(), params.shot.maxBullets, weaponLight);
	// （チュートリアルでは、的に触れても、ダメージを受けない）
	if (!IsTutorial() && !player_.IsDead() && !phases_.IsCleared() && enemies_.IsTouchingPlayer(player_.GetPosition(), Shooter::Config::kPlayerRadius)) {
		// 無敵中は、ダメージを受けないので、何も起きない。受けたら、被弾の演出と音（倒れたなら、倒れた演出）
		if (player_.TakeDamage(params.enemy.contactDamage)) {
			const Vector3 chest = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kPlayerChestHeight, 0.0f };
			feedback_.Push(player_.IsDead() ? Shooter::FeedbackType::kPlayerDied : Shooter::FeedbackType::kPlayerHit, chest);
		}
	}

	// ゲームの流れ: 生きている間は、生存時間を進める（クリアしたら止める）。
	// 倒れたら、またはクリアしたら、少し待って（または決定の操作で）、暗転して結果の画面へ
	if (phases_.IsCleared()) {
		clearTimer_ += deltaTime;
		const bool skip = clearTimer_ > Shooter::Config::kDeathSkipLockTime && Shooter::IsConfirmPressed(framework->GetInput());
		if (!leaving_ && (clearTimer_ >= Shooter::Config::kClearToResultDelay || skip)) {
			if (skip) {
				Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kConfirm);
			}
			FinishPlay(true);
		}
	} else if (!player_.IsDead()) {
		survivalTime_ += deltaTime;
	} else {
		deathTimer_ += deltaTime;
		const bool skip = deathTimer_ > Shooter::Config::kDeathSkipLockTime && Shooter::IsConfirmPressed(framework->GetInput());
		if (!leaving_ && (deathTimer_ >= Shooter::Config::kDeathToResultDelay || skip)) {
			if (skip) {
				Shooter::GameAudio::Get().PlaySe(Shooter::SeId::kConfirm);
			}
			FinishPlay(false);
		}
	}

	hudTime_ += deltaTime;
	UpdateHud(deltaTime);
	arena_.Update(deltaTime);
	UpdatePhaseHud();
	UpdatePhaseAnnounce(deltaTime);
	flashTimer_ = (std::max)(0.0f, flashTimer_ - deltaTime);
	flashOverlay_->SetColor(Vector4{ flashColor_.x, flashColor_.y, flashColor_.z, flashColor_.w * (flashTimer_ / Shooter::Config::kPhaseFlashTime) });

	// 照準: 自機から一定の距離の、狙う向きに出し、自機と点線で結ぶ（狙っていない・倒れた間は、出さない）
	reticle_.Update(deltaTime, player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f }, aimDirection_, aiming_ && !player_.IsDead());

	// 追従カメラは、自機の更新後に動かす
	cameraMgr->GetController()->Update(deltaTime);
}

void GameScene::Draw(ID3D12GraphicsCommandList* commandList) {
	Framework* framework = GetFramework();
	ConstantBufferAllocator& constantBuffers = *framework->GetDirectX()->GetFrameContext()->constantBuffers;

	// 不透明なモデルを、ブレンドなしで描く（パイプライン・ライト・カメラは Object3dCommon がセットする）
	framework->GetObject3dCommon()->PreDraw(BlendMode::kNone);
	arena_.Draw();
	reticle_.Draw();
	player_.Draw();
	bullets_.Draw();
	enemies_.Draw();
	enemyShots_.Draw();
	effects_.Draw(framework, commandList, constantBuffers); // 火花・爆発（加算ブレンド）

	// HUD: 半透明に重ねるので、通常のブレンドで描く
	framework->GetSpriteCommon()->PreDraw(BlendMode::kNormal);
	if (player_.IsDead()) {
		deathOverlay_->Draw();
	}
	if (flashTimer_ > 0.0f) {
		flashOverlay_->Draw();
	}
	for (size_t i = 0; i < heartsFull_.size(); ++i) {
		const bool alive = static_cast<int>(i) < player_.GetHealth().hp;
		(alive ? heartsFull_[i] : heartsEmpty_[i])->Draw();
	}
	if (heartPopTimer_ > 0.0f) {
		heartPop_->Draw();
	}
	{
		const int available = bullets_.GetAvailableShots();
		for (size_t i = 0; i < ammoFull_.size(); ++i) {
			(static_cast<int>(i) < available ? ammoFull_[i] : ammoEmpty_[i])->Draw();
		}
	}
	for (auto& row : controlRows_) {
		row->Draw();
	}
	pauseControl_->Draw();
	if (IsTutorial()) {
		skipControl_->Draw();
	}
	if (IsTutorial()) {
		tutorialOverlay_.Draw(); // フェーズのゲージの代わりに、チュートリアルの説明
	} else {
		for (size_t i = 0; i < phaseBacks_.size(); ++i) {
			phaseBacks_[i]->Draw();
			phaseFills_[i]->Draw();
		}
		DrawPhaseAnnounce();
	}
	if (paused_) {
		// ポーズのメニュー: 画面を暗くして、その上に重ねる
		pauseDim_->Draw();
		pausePanel_->Draw();
		pauseTitle_->Draw();
		pauseHighlight_->Draw();
		for (auto& item : pauseItems_) {
			item->Draw();
		}
		pauseHint_->Draw();
	}
	fade_.Draw(); // 暗転は、最後に重ねる
}

void GameScene::Finalize() {
	// カメラは、シーンをまたいで残るので、このシーンのメンバを指したまま・設定を変えたままにならないようにする
	CameraManager* cameraMgr = GetFramework()->GetCameraManager();
	CameraController* controller = cameraMgr->GetController();
	controller->SetTarget(nullptr);
	controller->SetEnabled(false);
	controller->ClearBounds();
	Camera* camera = cameraMgr->GetCamera();
	camera->SetProjectionType(savedProjection_);
	camera->GetOrthoHeight() = savedOrthoHeight_;
	camera->GetTranslate() = savedTranslate_;
	camera->SetRotation(Vector3{ 0.0f, 0.0f, 0.0f });
	camera->Update();

	bullets_.Clear();
	effects_.Clear();
	enemies_.Clear();
	enemyShots_.Clear();
}
