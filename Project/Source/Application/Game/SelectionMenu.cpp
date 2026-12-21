#include "SelectionMenu.h"
#include <cmath>
#include "GameAudio.h"
#include "GameInput.h"
#include "Core/WinApp.h"

using namespace Engine;

namespace Shooter {

namespace {

constexpr float kHighlightWidth = 300.0f; // 選んでいる項目の帯の幅
constexpr float kHighlightPadding = 8.0f; // 帯の、文字の上下の余白
constexpr float kHintMargin = 24.0f;      // 決定のボタンの、画面の右端・下端からの余白

const Vector4 kSelectedColor = { 1.0f, 0.9f, 0.45f, 1.0f };     // 選んでいる: 金色
const Vector4 kUnselectedColor = { 0.55f, 0.57f, 0.65f, 1.0f }; // 選んでいない: 灰色

} // namespace

void SelectionMenu::Initialize(AssetFactory* assetFactory, GameAudio* audio, const std::vector<const char*>& itemPaths, float top, float spacing) {
	audio_ = audio;
	const float screenWidth = static_cast<float>(WinApp::kClientWidth);
	const float screenHeight = static_cast<float>(WinApp::kClientHeight);
	items_.clear();
	for (size_t i = 0; i < itemPaths.size(); ++i) {
		items_.push_back(assetFactory->CreateSprite(assetFactory->LoadTexture(itemPaths[i])));
		Sprite& item = *items_.back();
		item.SetPosition(Vector2{ (screenWidth - item.GetSize().x) * 0.5f, top + spacing * static_cast<float>(i) });
	}
	const float itemHeight = items_.empty() ? 0.0f : items_[0]->GetSize().y;
	highlight_ = CreateColorBox(assetFactory, (screenWidth - kHighlightWidth) * 0.5f, 0.0f,
		kHighlightWidth, itemHeight + kHighlightPadding * 2.0f, Vector4{ 1.0f, 0.8f, 0.25f, 0.3f });

	// 決定のボタン: [SPACE] / (A) を、画面の右下に、常に出す
	confirmHint_ = assetFactory->CreateSprite(assetFactory->LoadTexture("Resource/UI/control_recall.png"));
	confirmHint_->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, 0.9f });
	confirmHint_->SetPosition(Vector2{ screenWidth - kHintMargin - confirmHint_->GetSize().x, screenHeight - kHintMargin - confirmHint_->GetSize().y });

	cursor_ = std::make_unique<MenuCursor>(static_cast<int>(items_.size()));
	time_ = 0.0f;
	Refresh();
}

int SelectionMenu::Update(float deltaTime, Input* input, bool acceptInput) {
	time_ += deltaTime;
	int decided = -1;
	if (acceptInput && !items_.empty()) {
		if (cursor_->Update(ReadMenuNav(input), deltaTime)) {
			audio_->PlaySe(SeId::kCursor);
		}
		if (IsMenuConfirmPressed(input)) {
			audio_->PlaySe(SeId::kConfirm);
			decided = cursor_->GetIndex();
		}
	}
	Refresh();
	return decided;
}

void SelectionMenu::Refresh() {
	if (items_.empty()) {
		return;
	}
	const int selected = cursor_->GetIndex();
	for (size_t i = 0; i < items_.size(); ++i) {
		items_[i]->SetColor(static_cast<int>(i) == selected ? kSelectedColor : kUnselectedColor);
	}
	const float pulse = 0.5f + 0.5f * std::sin(time_ * 6.0f);
	highlight_->SetPosition(Vector2{ highlight_->GetPosition().x, items_[static_cast<size_t>(selected)]->GetPosition().y - kHighlightPadding });
	highlight_->SetColor(Vector4{ 1.0f, 0.8f, 0.25f, 0.18f + 0.17f * pulse });
}

void SelectionMenu::Draw() {
	if (!items_.empty()) {
		highlight_->Draw();
	}
	for (auto& item : items_) {
		item->Draw();
	}
	confirmHint_->Draw();
}

} // namespace Shooter
