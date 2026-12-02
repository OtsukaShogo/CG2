#include "GameScene.h"

#include <algorithm>
#include <cmath>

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
	kPauseRetry,  // 最初からやり直す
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

// 文字の画像を読み、中央揃えのスプライトにする（位置は、あとで決める）
std::unique_ptr<Sprite> CreateLabel(AssetFactory* assetFactory, const char* path) {
	return assetFactory->CreateSprite(assetFactory->LoadTexture(path));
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
	player_.Initialize(assetFactory, Vector3{ 0.0f, 0.0f, 0.0f }, params);
	bullets_.Initialize(assetFactory, Shooter::Config::kBulletPoolCapacity, params);
	effects_.Initialize(framework);
	enemies_.Initialize(assetFactory, Shooter::Config::kEnemyPoolCapacity, params);

	// 照準: 地面に置く、薄い円盤（光を受けず、常に見えるようにする）
	reticle_ = assetFactory->CreateModelInstance(assetFactory->CreatePrimitiveModelData(PrimitiveType::kCylinder));
	reticle_->GetScale() = Vector3{ Shooter::Config::kReticleRadius * 2.0f, 0.02f, Shooter::Config::kReticleRadius * 2.0f };
	reticle_->SetColor(Vector4{ 1.0f, 0.35f, 0.3f, 1.0f });
	reticle_->GetMaterial().SetEnableLighting(false);

	// HUD: 体力のバー（背景の枠と、中身）と、倒れたときに画面を赤く染める板。すべて、白い1x1のテクスチャに色を掛けて作る
	const Vector2 barOrigin = { Shooter::Config::kHudMargin, Shooter::Config::kHudMargin };
	hpBack_ = assetFactory->CreateSprite(Shooter::Config::kHpBarWidth, Shooter::Config::kHpBarHeight);
	hpBack_->SetColor(Vector4{ 0.0f, 0.0f, 0.0f, 0.6f });
	hpBack_->SetPosition(barOrigin);
	hpFill_ = assetFactory->CreateSprite(Shooter::Config::kHpBarWidth - Shooter::Config::kHpBarBorder * 2.0f, Shooter::Config::kHpBarHeight - Shooter::Config::kHpBarBorder * 2.0f);
	hpFill_->SetPosition(Vector2{ barOrigin.x + Shooter::Config::kHpBarBorder, barOrigin.y + Shooter::Config::kHpBarBorder });
	deathOverlay_ = assetFactory->CreateSprite(static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight));
	deathOverlay_->SetColor(Vector4{ 0.7f, 0.05f, 0.05f, 0.35f });
	flashOverlay_ = assetFactory->CreateSprite(static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight));
	UpdateHud();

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
		const char* itemPaths[kPauseItemCount] = { "Resource/UI/pause_resume.png", "Resource/UI/pause_retry.png", "Resource/UI/pause_title_menu.png" };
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

	// 斜めから見るので、光は、手前上から奥へ向かう向きにして、箱の側面にも陰影が出るようにする
	light_.GetDirectionalLight()->direction = Normalize(Vector3{ -0.4f, -1.0f, 0.6f });

	SetupCamera();

	// ゲームの流れ: 新しいプレイの開始（直近の結果を消し、ベストは残す）。暗転から明るくしながら始める
	Shooter::GameSession::Get().BeginPlay();
	Shooter::GameAudio::Get().PlayBgm(Shooter::BgmId::kGame);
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
		// フェーズを生き残った: 残っている敵を、まとめて爆発させて、一息つける。最後のフェーズなら、クリア
		enemies_.DestroyAll(feedback_);
		const Vector3 chest = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kPlayerChestHeight, 0.0f };
		feedback_.Push(Shooter::FeedbackType::kPhaseCleared, chest, Vector3{ 0.0f, 0.0f, 0.0f }, phases_.GetClearedCount());
		StartFlash(result.cleared ? Vector4{ 1.0f, 0.85f, 0.3f, 0.75f } : Vector4{ 1.0f, 0.9f, 0.5f, 0.45f });
	}
	if (result.phaseStarted) {
		StartFlash(Vector4{ 1.0f, 1.0f, 1.0f, 0.25f }); // 次のフェーズの始まり（控えめに）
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

void GameScene::FinishPlay(bool cleared) {
	Shooter::GameResult result;
	result.kills = enemies_.GetKillCount();
	result.survivalTime = survivalTime_;
	result.cleared = cleared;
	result.phasesCleared = phases_.GetClearedCount();
	result.phaseCount = static_cast<int>(Params().flow.phases.size());
	Shooter::GameSession::Get().Record(result); // 結果の画面が読む結果を、ここで確定する
	LeaveTo("GameOver");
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
			LeaveTo("Game"); // 結果は記録しない（途中でやめたプレイなので）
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
	reticleVisible_ = false;

	if (aimSource_ == Shooter::AimSource::kMouse) {
		// マウス: カーソルを通る視線と、弾の高さの水平面との交点を狙う
		aiming_ = true;
		Vector3 point;
		if (mouse.IsInsideWindow() && camera->ScreenToWorldOnPlane(mouse.GetPosition(), Shooter::Config::kBulletHeight, &point)) {
			aimDirection_ = Shooter::AimDirectionFromPoint(playerPosition, point, aimDirection_);
			aimPoint_ = Vector3{ point.x, 0.0f, point.z };
			reticleVisible_ = true;
		}
	} else if (stickActive) {
		// ゲームパッド: 右スティックを倒した向きへ（画面基準 → カメラの向きに合わせる）
		aiming_ = true;
		const Vector3 world = Shooter::MoveInputToWorld(rightStick, screenRight, screenUp);
		aimDirection_ = Normalize(world);
		aimPoint_ = playerPosition + aimDirection_ * Shooter::Config::kPadReticleDistance;
		aimPoint_.y = 0.0f;
		reticleVisible_ = true;
	} else {
		aiming_ = false; // スティックを離している間は、狙っていない（直近の向きは覚えておく）
	}
}

void GameScene::UpdateHud() {
	const float ratio = Shooter::HealthRatio(player_.GetHealth());
	const float fullWidth = Shooter::Config::kHpBarWidth - Shooter::Config::kHpBarBorder * 2.0f;
	hpFill_->SetSize(Vector2{ fullWidth * ratio, Shooter::Config::kHpBarHeight - Shooter::Config::kHpBarBorder * 2.0f });
	// 体力が減るほど、緑から赤へ
	hpFill_->SetColor(Vector4{ 1.0f - ratio * 0.7f, 0.3f + ratio * 0.6f, 0.25f, 1.0f });

	// 残りの弾: 同時に飛べる数だけ四角を並べ（調整の画面で数を変えたら、並べ直す）、撃てる数だけ明るくする
	const int pipCount = (std::min)(Params().shot.maxBullets, Shooter::Config::kAmmoPipMaxShown);
	if (static_cast<int>(ammoPips_.size()) != pipCount) {
		AssetFactory* assetFactory = GetFramework()->GetAssetFactory();
		ammoPips_.clear();
		const float top = Shooter::Config::kHudMargin + Shooter::Config::kHpBarHeight + Shooter::Config::kAmmoPipTopGap;
		for (int i = 0; i < pipCount; ++i) {
			const float x = Shooter::Config::kHudMargin + static_cast<float>(i) * (Shooter::Config::kAmmoPipSize + Shooter::Config::kAmmoPipGap);
			ammoPips_.push_back(Shooter::CreateColorBox(assetFactory, x, top, Shooter::Config::kAmmoPipSize, Shooter::Config::kAmmoPipSize, Vector4{ 1.0f, 1.0f, 1.0f, 1.0f }));
		}
	}
	// 弾が止まって回収待ちの間は、撃てない四角が、橙に点滅する（呼び戻しを促す）
	const int available = bullets_.GetAvailableShots();
	const bool resting = bullets_.HasRestingBullets();
	const float blink = 0.5f + 0.5f * std::sin(hudTime_ * 8.0f);
	for (int i = 0; i < pipCount; ++i) {
		Vector4 color = { 0.0f, 0.0f, 0.0f, 0.5f };
		if (i < available) {
			color = { 1.0f, 0.9f, 0.3f, 1.0f };
		} else if (resting) {
			color = { 1.0f, 0.5f, 0.15f, 0.35f + 0.65f * blink };
		}
		ammoPips_[static_cast<size_t>(i)]->SetColor(color);
	}
}

bool GameScene::IsFirePressed() const {
	Input* input = GetFramework()->GetInput();
	bool pressed = input->GetMouse().TriggerButton(MouseButton::kLeft);
#ifdef USE_IMGUI
	if (ImGui::GetIO().WantCaptureMouse) {
		pressed = false; // ImGui のウィンドウをクリックしたときは、撃たない
	}
#endif

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		// 右スティックは、狙う向きを決めるだけで、倒しても撃たない（撃つのは RT）
		pressed = pressed || input->GetGamepad(padIndex).TriggerRightTrigger();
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

#ifdef USE_IMGUI
	CameraManager* cameraMgr = framework->GetCameraManager();
	const Shooter::GameParams& params = Params();

	// 調整の画面: 書き換えた値は、すぐに効く。アリーナの広さが変わったら、壁を並べ直す
	if (paramsEditor_.Draw(Shooter::GameParamsStore::Get(), Shooter::Config::kGameParamsPath, deltaTime).arenaChanged) {
		ApplyArenaSize();
	}

	ImGui::Begin("Shooter");
	ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
	ImGui::Text("Move: WASD / Arrow keys / Left stick");
	ImGui::Text("Aim: Mouse / Right stick   Fire: Left click / RT   Recall: Space / A");
	ImGui::Text("Aim source: %s   Bullets: %d", aimSource_ == Shooter::AimSource::kMouse ? "Mouse" : "Gamepad", static_cast<int>(bullets_.GetActiveCount()));
	ImGui::Text("HP: %d / %d   Kills: %d   Time: %.1f", player_.GetHealth().hp, player_.GetHealth().maxHp, enemies_.GetKillCount(), survivalTime_);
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
			ChangeScene("Game");
		}
	}
	ImGui::Text("Enemies: %d", static_cast<int>(enemies_.GetActiveCount()));
	bool spawning = enemies_.IsSpawningEnabled();
	if (ImGui::Checkbox("Spawn Enemies", &spawning)) {
		enemies_.SetSpawningEnabled(spawning);
	}
	if (ImGui::Button("Clear Enemies")) {
		enemies_.DestroyAll(feedback_);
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
		if (reticleVisible_) {
			// 自機から照準までの線（弾が進む向き）
			const Vector3 from = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f };
			debugDraw->Line(from, Vector3{ aimPoint_.x, Shooter::Config::kBulletHeight, aimPoint_.z }, Vector4{ 1.0f, 0.4f, 0.3f, 0.6f });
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
	player_.Update(deltaTime, ReadMoveDirection(screenRight, screenUp), aiming_ ? aimDirection_ : Vector3{ 0.0f, 0.0f, 0.0f }, arena_);

	// 回収ボタン（押した瞬間）: 外へ飛んでいる弾・止まっている弾を、呼び戻す。
	// 射撃ボタン（押した瞬間）: 弾が手元にあれば、撃つ（前に撃ってから fireInterval 経っていれば）。
	// 倒れている間は、どちらもできない（飛んでいる弾は、そのまま）
	const Vector3 recallTarget = player_.GetPosition() + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f };
	fireCooldown_ = (std::max)(0.0f, fireCooldown_ - deltaTime);
	if (!player_.IsDead()) {
		if (IsRecallPressed() && bullets_.HasOutgoingBullets()) {
			bullets_.Recall(recallTarget, feedback_);
		}
		if (IsFirePressed() && fireCooldown_ <= 0.0f && bullets_.GetAvailableShots() > 0) {
			// 撃つ向き: 狙っていればその向き。ゲームパッドで右スティックを離していれば、自機が向いている向き
			const Vector3 fireDirection = aiming_ ? aimDirection_ : Vector3{ std::sin(player_.GetYaw()), 0.0f, std::cos(player_.GetYaw()) };
			// 弾は、自機の位置から、少し前に出た高さ（弾の高さ）で発射する
			const Vector3 muzzle = player_.GetPosition() + fireDirection * Shooter::Config::kMuzzleDistance + Vector3{ 0.0f, Shooter::Config::kBulletHeight, 0.0f };
			if (bullets_.Fire(muzzle, fireDirection, feedback_)) {
				fireCooldown_ = params.shot.fireInterval;
			}
		}
	}
	// フェーズ: 時間を進める（フェーズを越えたら、敵を一掃する）。敵は、戦闘中だけ出てくる
	UpdatePhases(deltaTime);

	// 戦闘: 敵が動いてから、弾の命中を調べる（最新の敵の位置に対して）。そのあと、敵が自機に触れていたらダメージ
	enemies_.Update(deltaTime, player_.GetPosition(), Shooter::Config::kPlayerRadius, arena_, phases_.GetCurrentPhase(params.flow), phases_.IsBattle());
	bullets_.Update(deltaTime, arena_.GetWalls(), enemies_, feedback_, recallTarget);
	if (!player_.IsDead() && !phases_.IsCleared() && enemies_.IsTouchingPlayer(player_.GetPosition(), Shooter::Config::kPlayerRadius)) {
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

	UpdateHud();
	hudTime_ += deltaTime;
	UpdatePhaseHud();
	flashTimer_ = (std::max)(0.0f, flashTimer_ - deltaTime);
	flashOverlay_->SetColor(Vector4{ flashColor_.x, flashColor_.y, flashColor_.z, flashColor_.w * (flashTimer_ / Shooter::Config::kPhaseFlashTime) });

	// 照準の円盤の位置
	reticle_->GetTranslate() = Vector3{ aimPoint_.x, 0.03f, aimPoint_.z };

	// 追従カメラは、自機の更新後に動かす
	cameraMgr->GetController()->Update(deltaTime);
}

void GameScene::Draw(ID3D12GraphicsCommandList* commandList) {
	Framework* framework = GetFramework();
	const Matrix4x4& viewProjection = framework->GetCameraManager()->GetViewProjection();

	// 不透明なモデルを、ブレンドなしで描く
	framework->GetPipelineStateManager()->SetPipeline(commandList, PipelineStateManager::kObject3D, BlendMode::kNone);
	ConstantBufferAllocator& constantBuffers = *framework->GetDirectX()->GetFrameContext()->constantBuffers;
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), light_.GetDirectionalLightAddress(constantBuffers));

	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kCamera),
		framework->GetCameraManager()->GetActiveCamera()->GetCameraAddress(constantBuffers));

	arena_.Draw(viewProjection);
	if (reticleVisible_) {
		reticle_->Draw(viewProjection);
	}
	player_.Draw(viewProjection);
	bullets_.Draw(viewProjection);
	enemies_.Draw(viewProjection);
	effects_.Draw(framework, commandList, constantBuffers, light_.GetDirectionalLightAddress(constantBuffers)); // 火花・爆発（加算ブレンド）

	// HUD: 半透明に重ねるので、通常のブレンドで描く
	framework->GetSpriteCommon()->PreDraw(BlendMode::kNormal);
	if (player_.IsDead()) {
		deathOverlay_->Draw();
	}
	if (flashTimer_ > 0.0f) {
		flashOverlay_->Draw();
	}
	hpBack_->Draw();
	hpFill_->Draw();
	for (auto& pip : ammoPips_) {
		pip->Draw();
	}
	for (size_t i = 0; i < phaseBacks_.size(); ++i) {
		phaseBacks_[i]->Draw();
		phaseFills_[i]->Draw();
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
}
