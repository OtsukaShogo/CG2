#include "Reticle.h"
#include <cmath>
#include "ShooterConfig.h"
#include "ShootingMath.h"

using namespace Engine;

namespace Shooter {

namespace {

constexpr float kTwoPi = 6.2831853f;
constexpr float kRingThickness = 0.045f; // 輪の線の太さ
constexpr float kTickLength = 0.3f;      // 目盛りの長さ（輪をまたいで、内と外に出る）
constexpr float kTickInner = 0.22f;      // 目盛りの内側の端の、中心からの距離（中心は空けて、狙う先が見えるように）
constexpr float kLineHeight = 0.03f;     // 線の高さ（薄い板）
constexpr float kDotLength = 0.14f;      // 点線の点の長さ（進む向き）
constexpr float kDotWidth = 0.05f;
constexpr float kLineStart = 0.9f;       // 点線を始める、自機の中心からの距離（砲口のあたり）

const Vector4 kReticleColor = { 1.0f, 0.3f, 0.7f, 1.0f }; // 照準: ネオンのピンク
const Vector4 kDotColor = { 0.85f, 0.25f, 0.6f, 1.0f };   // 点線: 照準より少し暗く（照準を目立たせる）

std::unique_ptr<Model> CreateGlowBox(AssetFactory* assetFactory, const std::shared_ptr<ModelData>& box, const Vector4& color) {
	std::unique_ptr<Model> model = assetFactory->CreateModelInstance(box);
	model->SetColor(color);
	model->GetMaterial().SetEnableLighting(false);
	return model;
}

} // namespace

void Reticle::Initialize(AssetFactory* assetFactory) {
	auto box = assetFactory->CreatePrimitiveModelData(PrimitiveType::kBox);
	for (auto& segment : ring_) {
		segment = CreateGlowBox(assetFactory, box, kReticleColor);
	}
	for (auto& tick : ticks_) {
		tick = CreateGlowBox(assetFactory, box, kReticleColor);
	}
	centerDot_ = CreateGlowBox(assetFactory, box, kReticleColor);
	for (auto& dot : dots_) {
		dot = CreateGlowBox(assetFactory, box, kDotColor);
	}
}

void Reticle::Update(float deltaTime, const Vector3& origin, const Vector3& direction, bool visible) {
	visible_ = visible;
	if (!visible_) {
		return;
	}
	const float yaw = std::atan2(direction.x, direction.z);
	const float radius = Config::kReticleRadius;
	center_ = origin + direction * Config::kReticleDistance;

	// 輪: 短い箱を、円周に沿って並べる（箱の長い辺を、円の接線の向きにする）
	const float segmentLength = kTwoPi * radius / static_cast<float>(kRingSegments) * 1.05f; // 継ぎ目に隙間が出ないよう、少し長く
	for (int i = 0; i < kRingSegments; ++i) {
		const float angle = yaw + kTwoPi * static_cast<float>(i) / static_cast<float>(kRingSegments);
		const Vector3 outward = Vector3{ std::sin(angle), 0.0f, std::cos(angle) };
		Model& segment = *ring_[static_cast<size_t>(i)];
		segment.GetTranslate() = center_ + outward * radius;
		segment.GetRotate() = Vector3{ 0.0f, angle, 0.0f };
		segment.GetScale() = Vector3{ segmentLength, kLineHeight, kRingThickness };
	}

	// 十字の目盛り: 狙う向きと、その横・後ろの4か所に、輪をまたぐ短い線（1本は、自機の方を向いて、点線とつながる）
	for (int i = 0; i < kTicks; ++i) {
		const float angle = yaw + kTwoPi * static_cast<float>(i) / static_cast<float>(kTicks);
		const Vector3 outward = Vector3{ std::sin(angle), 0.0f, std::cos(angle) };
		Model& tick = *ticks_[static_cast<size_t>(i)];
		tick.GetTranslate() = center_ + outward * (kTickInner + kTickLength * 0.5f);
		tick.GetRotate() = Vector3{ 0.0f, angle, 0.0f };
		tick.GetScale() = Vector3{ kRingThickness, kLineHeight, kTickLength };
	}

	// 中心の点
	centerDot_->GetTranslate() = center_;
	centerDot_->GetRotate() = Vector3{ 0.0f, yaw + 0.7854f, 0.0f }; // ひし形に見えるよう、45度回す
	centerDot_->GetScale() = Vector3{ 0.08f, kLineHeight, 0.08f };

	// 点線: 砲口のあたりから、照準の輪の手前まで。時間とともに、照準の方へ流す
	phase_ += deltaTime * Config::kReticleDotSpeed;
	if (phase_ > Config::kReticleDotSpacing) {
		phase_ = std::fmod(phase_, Config::kReticleDotSpacing);
	}
	Vector3 points[kMaxDots];
	const Vector3 from = origin + direction * kLineStart;
	const Vector3 to = center_ - direction * (radius + 0.12f);
	dotCount_ = LayoutDottedLine(from, to, Config::kReticleDotSpacing, phase_, points, kMaxDots);
	for (int i = 0; i < dotCount_; ++i) {
		Model& dot = *dots_[static_cast<size_t>(i)];
		dot.GetTranslate() = points[i];
		dot.GetRotate() = Vector3{ 0.0f, yaw, 0.0f };
		dot.GetScale() = Vector3{ kDotWidth, kLineHeight, kDotLength };
	}
}

void Reticle::Draw(const Matrix4x4& viewProjection) {
	if (!visible_) {
		return;
	}
	for (int i = 0; i < dotCount_; ++i) {
		dots_[static_cast<size_t>(i)]->Draw(viewProjection);
	}
	for (auto& segment : ring_) {
		segment->Draw(viewProjection);
	}
	for (auto& tick : ticks_) {
		tick->Draw(viewProjection);
	}
	centerDot_->Draw(viewProjection);
}

} // namespace Shooter
