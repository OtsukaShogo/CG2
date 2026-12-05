#include "TutorialOverlay.h"
#include <algorithm>
#include "GameInput.h"
#include "HudAnimation.h"
#include "../../Engine/Core/WinApp.h"

using namespace Engine;

namespace Shooter {

namespace {

// 配置（ピクセル。画面の上からの位置）
constexpr float kLabelCenterY = 34.0f;   // 「TUTORIAL」の中心
constexpr float kPromptCenterY = 100.0f; // 説明の中心
constexpr float kGaugeTop = 142.0f;      // ゲージの上端
constexpr float kGaugeWidth = 320.0f;
constexpr float kGaugeHeight = 8.0f;
constexpr float kGaugeBorder = 2.0f;
constexpr float kOkCenterY = 205.0f;     // 「OK!」の中心

// 動き（秒）
constexpr float kPromptInTime = 0.35f;     // 説明が出て、落ち着くまで
constexpr float kPromptStartScale = 0.6f;  // 説明が出た瞬間の大きさ
constexpr float kOkInTime = 0.3f;          // 「OK!」が出て、落ち着くまで
constexpr float kOkStartScale = 1.8f;      // 「OK!」が出た瞬間の大きさ（大きく出て、弾みながら縮む）
constexpr float kOutTime = 0.25f;          // 次の段階に移る直前の、縮みながら消える時間
constexpr float kOutScale = 0.85f;         // 消える瞬間の大きさ

// 段階ごとの説明の画像（TutorialStep の順）
constexpr const char* kPromptPaths[kTutorialStepCount] = {
	"Resource/UI/tutorial_move.png",
	"Resource/UI/tutorial_fire.png",
	"Resource/UI/tutorial_recall.png",
	"Resource/UI/tutorial_powerup.png",
	"Resource/UI/tutorial_defeat.png",
};

const Vector4 kGaugeBackColor = { 0.0f, 0.0f, 0.0f, 0.6f };
const Vector4 kGaugeColor = { 0.35f, 0.85f, 1.0f, 1.0f };     // 進んでいる間: 水色
const Vector4 kGaugeDoneColor = { 0.4f, 1.0f, 0.55f, 1.0f };  // 条件を満たした: 緑

float Lerp(float a, float b, float t) {
	return a + (b - a) * t;
}

} // namespace

TutorialOverlay::Item TutorialOverlay::CreateItem(AssetFactory* assetFactory, const char* path) {
	Item item;
	item.sprite = assetFactory->CreateSprite(assetFactory->LoadTexture(path));
	item.sprite->SetAnchorPoint(Vector2{ 0.5f, 0.5f });
	item.baseSize = item.sprite->GetSize();
	return item;
}

void TutorialOverlay::Place(Item& item, const Vector2& center, float scale, float alpha) {
	item.sprite->SetSize(Vector2{ item.baseSize.x * scale, item.baseSize.y * scale });
	item.sprite->SetPosition(center);
	item.sprite->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, alpha }); // 色は画像に焼き込んであるので、白（透明度だけ変える）
}

void TutorialOverlay::Initialize(AssetFactory* assetFactory) {
	label_ = CreateItem(assetFactory, "Resource/UI/tutorial_label.png");
	for (int i = 0; i < kTutorialStepCount; ++i) {
		prompts_[static_cast<size_t>(i)] = CreateItem(assetFactory, kPromptPaths[i]);
	}
	ok_ = CreateItem(assetFactory, "Resource/UI/tutorial_ok.png");
	const float gaugeLeft = (static_cast<float>(WinApp::kClientWidth) - kGaugeWidth) * 0.5f;
	gaugeBack_ = CreateColorBox(assetFactory, gaugeLeft, kGaugeTop, kGaugeWidth, kGaugeHeight, kGaugeBackColor);
	gaugeFill_ = CreateColorBox(assetFactory, gaugeLeft + kGaugeBorder, kGaugeTop + kGaugeBorder, 0.0f, kGaugeHeight - kGaugeBorder * 2.0f, kGaugeColor);
	Place(label_, Vector2{ static_cast<float>(WinApp::kClientWidth) * 0.5f, kLabelCenterY }, 1.0f, 0.9f);
}

void TutorialOverlay::Update(const TutorialDirector& director) {
	promptIndex_ = director.IsFinished() ? -1 : director.GetStepIndex();
	// 「OK!」は、操作を試す段階だけ（反射で強化の説明は、時間で次へ進むだけなので、出さない）
	okVisible_ = director.IsStepCompleted() && TutorialDirector::ShowsAchievement(director.GetStep());
	if (promptIndex_ < 0) {
		return;
	}
	const float centerX = static_cast<float>(WinApp::kClientWidth) * 0.5f;

	// 説明: 段階が始まったら、小さい状態から、弾むように広がって出る
	const float in = (std::min)(director.GetStepElapsed() / kPromptInTime, 1.0f);
	float promptScale = Lerp(kPromptStartScale, 1.0f, EaseOutBack(in));
	float promptAlpha = EaseOutCubic(in);

	// 条件を満たしたら: 「OK!」が大きく出て、弾みながら縮む。次の段階に移る直前に、説明と一緒に、縮みながら消える
	// （「OK!」を出さない段階でも、説明は同じように消える）
	if (director.IsStepCompleted()) {
		const float completed = director.GetCompletedElapsed();
		const float okIn = (std::min)(completed / kOkInTime, 1.0f);
		float okScale = Lerp(kOkStartScale, 1.0f, EaseOutBack(okIn));
		float okAlpha = EaseOutCubic(okIn);
		const float outStart = TutorialDirector::kStepGap - kOutTime;
		if (completed > outStart) {
			const float out = EaseInCubic((completed - outStart) / kOutTime);
			const float shrink = Lerp(1.0f, kOutScale, out);
			promptScale *= shrink;
			promptAlpha *= 1.0f - out;
			okScale *= shrink;
			okAlpha *= 1.0f - out;
		}
		if (okVisible_) {
			Place(ok_, Vector2{ centerX, kOkCenterY }, okScale, okAlpha);
		}
	}
	Place(prompts_[static_cast<size_t>(promptIndex_)], Vector2{ centerX, kPromptCenterY }, promptScale, promptAlpha);

	// ゲージ: 進み具合の長さ。条件を満たしたら緑。説明と一緒に、出て・消える
	const float fullWidth = kGaugeWidth - kGaugeBorder * 2.0f;
	gaugeFill_->SetSize(Vector2{ fullWidth * director.GetProgress(), kGaugeHeight - kGaugeBorder * 2.0f });
	const Vector4 fill = okVisible_ ? kGaugeDoneColor : kGaugeColor; // 達成を知らせる段階だけ、緑にする
	gaugeFill_->SetColor(Vector4{ fill.x, fill.y, fill.z, fill.w * promptAlpha });
	gaugeBack_->SetColor(Vector4{ kGaugeBackColor.x, kGaugeBackColor.y, kGaugeBackColor.z, kGaugeBackColor.w * promptAlpha });
}

void TutorialOverlay::Draw() {
	label_.sprite->Draw();
	if (promptIndex_ < 0) {
		return;
	}
	prompts_[static_cast<size_t>(promptIndex_)].sprite->Draw();
	gaugeBack_->Draw();
	gaugeFill_->Draw();
	if (okVisible_) {
		ok_.sprite->Draw();
	}
}

} // namespace Shooter
