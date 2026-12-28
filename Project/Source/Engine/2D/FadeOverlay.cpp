#include "FadeOverlay.h"
#include "Core/WinApp.h"

namespace Engine {

void FadeOverlay::Initialize(AssetFactory* assetFactory, float fadeInTime) {
	sprite_ = assetFactory->CreateSprite(static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight));
	sprite_->SetColor(color_);
	fade_.StartFadeIn(fadeInTime); // 真っ暗な状態から、すぐ明るくし始める（最初の1フレームが、一瞬明るく見えないように）
}

void FadeOverlay::StartFadeOut(float duration) {
	fade_.StartFadeOut(duration);
}

void FadeOverlay::Update(float deltaTime) {
	fade_.Update(deltaTime);
}

void FadeOverlay::Draw() {
	if (!sprite_ || fade_.GetAlpha() <= 0.0f) {
		return;
	}
	sprite_->SetColor(Vector4{ color_.x, color_.y, color_.z, fade_.GetAlpha() });
	sprite_->Draw();
}

} // namespace Engine
