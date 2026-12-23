#include "ParticleTemplates.h"
#include "Math/MathUtil.h"

namespace Engine {

namespace {

// EaseInCubic。序盤はゆっくり、終盤に向けて加速する
float EaseInCubic(float t) {
	return t * t * t;
}

// 炎の色を、寿命の進み具合から求める（白っぽい黄 → 橙 → 暗い赤。アルファは 1）
Vector4 FireColor(float t) {
	if (t < 0.4f) {
		const float k = t / 0.4f; // 黄 → 橙
		return { 1.0f, 0.95f - 0.5f * k, 0.55f - 0.45f * k, 1.0f };
	}
	const float k = (t - 0.4f) / 0.6f; // 橙 → 赤
	return { 1.0f - 0.5f * k, 0.45f - 0.4f * k, 0.1f - 0.1f * k, 1.0f };
}

} // namespace

namespace ParticleTemplates {

ParticleTemplate Fire() {
	ParticleTemplate t;
	t.appearance.blendMode = BlendMode::kAdd;

	EmitSettings& e = t.emit;
	e.count = 4;                              // 1/60 秒ごとに4個（もとの炎と同じ）
	e.direction = { 0.0f, 0.0f, 0.0f };       // 向きなし（ゆらぐだけ）
	e.spreadAngle = kPi;
	e.speedMin = 0.0f; e.speedMax = 0.5f;
	e.positionJitter = { 0.25f, 0.25f, 0.05f }; // 出す位置の近くに、小さくばらける
	e.lifetimeMin = 0.6f; e.lifetimeMax = 1.4f;
	e.sizeMin = 1.0f; e.sizeMax = 2.0f;
	e.endSizeRatio = 0.3f;                    // 燃え尽きるにつれて小さくなる
	e.startColor = FireColor(0.0f);           // 色は更新処理で決めるので、目安の値
	e.endColor = Vector4{ 0.5f, 0.05f, 0.0f, 0.0f };

	// 色は3段階で変え、透明になるのは終盤に急に（イージング）
	t.updater = [](Particle& particle, float) {
		const float progress = ParticleProgress(particle);
		Vector4 color = FireColor(progress);
		color.w = 1.0f - EaseInCubic(progress);
		particle.color = color;
	};
	return t;
}

ParticleTemplate Spark() {
	ParticleTemplate t;
	t.appearance.blendMode = BlendMode::kAdd;

	EmitSettings& e = t.emit;
	e.count = 20;
	e.direction = { 0.0f, 1.0f, 0.0f };   // 当たった面の向きなどに変えて使う
	e.spreadAngle = kPi * 0.5f;          // 半球
	e.speedMin = 3.0f; e.speedMax = 8.0f;
	e.lifetimeMin = 0.2f; e.lifetimeMax = 0.45f;
	e.sizeMin = 0.08f; e.sizeMax = 0.16f;
	e.endSizeRatio = 0.0f;
	e.startColor = { 1.0f, 0.95f, 0.7f, 1.0f };
	e.endColor = { 1.0f, 0.4f, 0.05f, 0.0f };
	e.acceleration = { 0.0f, -9.8f, 0.0f }; // 落ちる
	e.drag = 0.5f;
	return t;
}

ParticleTemplate Smoke() {
	ParticleTemplate t;
	// 通常ブレンドでは、テクスチャのアルファで形を切り抜く。circle.png はアルファを持たない（四隅が黒・不透明）ので、
	// 白一色で、アルファが中心から外へなめらかに 0 になる煙用のテクスチャを使う
	t.appearance.textureFilePath = "Resource/smoke.png";
	t.appearance.blendMode = BlendMode::kNormal; // 重ねても白くならない
	t.appearance.capacity = 512;

	EmitSettings& e = t.emit;
	e.count = 6;
	e.direction = { 0.0f, 1.0f, 0.0f };
	e.spreadAngle = 0.5f;
	e.speedMin = 0.3f; e.speedMax = 0.8f;
	e.lifetimeMin = 1.5f; e.lifetimeMax = 2.5f;
	e.sizeMin = 0.6f; e.sizeMax = 1.0f;
	e.endSizeRatio = 2.5f;                  // 膨らむ
	e.startColor = { 0.5f, 0.5f, 0.5f, 0.6f };
	e.endColor = { 0.3f, 0.3f, 0.3f, 0.0f };
	e.positionJitter = { 0.3f, 0.1f, 0.3f };
	e.acceleration = { 0.0f, 0.4f, 0.0f };  // 浮かぶ
	e.drag = 0.8f;
	e.rotationJitter = { 0.0f, 0.0f, kPi };
	e.angularVelocityMin = { 0.0f, 0.0f, -0.6f };
	e.angularVelocityMax = { 0.0f, 0.0f, 0.6f };
	e.fadeInRatio = 0.15f;
	return t;
}

ParticleTemplate Explosion() {
	ParticleTemplate t;
	t.appearance.blendMode = BlendMode::kAdd;

	EmitSettings& e = t.emit;
	e.count = 40;
	e.spreadAngle = kPi;                     // 全方向
	e.speedMin = 3.0f; e.speedMax = 9.0f;
	e.lifetimeMin = 0.4f; e.lifetimeMax = 0.8f;
	e.sizeMin = 0.5f; e.sizeMax = 0.9f;
	e.endSizeRatio = 0.3f;
	e.startColor = { 1.0f, 0.75f, 0.3f, 1.0f };
	e.endColor = { 0.6f, 0.1f, 0.02f, 0.0f };
	e.positionJitter = { 0.2f, 0.2f, 0.2f };
	e.acceleration = { 0.0f, -2.0f, 0.0f };
	e.drag = 2.5f;                           // 勢いよく出て、すぐ止まる
	e.rotationJitter = { 0.0f, 0.0f, kPi };
	return t;
}

ParticleTemplate Sparkle() {
	ParticleTemplate t;
	t.appearance.blendMode = BlendMode::kAdd;
	t.appearance.capacity = 512;

	EmitSettings& e = t.emit;
	e.count = 12;
	e.spreadAngle = kPi;
	e.speedMin = 0.2f; e.speedMax = 0.8f;
	e.lifetimeMin = 0.8f; e.lifetimeMax = 1.4f;
	e.sizeMin = 0.12f; e.sizeMax = 0.24f;
	e.endSizeRatio = 0.3f;
	e.startColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	e.endColor = { 0.5f, 0.8f, 1.0f, 0.0f };
	e.positionJitter = { 0.5f, 0.5f, 0.5f };
	e.acceleration = { 0.0f, 0.6f, 0.0f };   // 少しずつ上へ
	e.drag = 1.0f;
	e.rotationJitter = { 0.0f, 0.0f, kPi };
	e.angularVelocityMin = { 0.0f, 0.0f, -3.0f };
	e.angularVelocityMax = { 0.0f, 0.0f, 3.0f };
	e.fadeInRatio = 0.2f;
	return t;
}

ParticleTemplate Debris() {
	ParticleTemplate t;
	t.appearance.textureFilePath.clear();      // モデルのテクスチャ（基本図形は白）を使う
	t.appearance.primitive = PrimitiveType::kBox;
	t.appearance.useBillboard = false;
	t.appearance.blendMode = BlendMode::kNormal;
	t.appearance.capacity = 512;

	EmitSettings& e = t.emit;
	e.count = 12;
	e.direction = { 0.0f, 1.0f, 0.0f };
	e.spreadAngle = 1.2f;
	e.speedMin = 3.0f; e.speedMax = 7.0f;
	e.lifetimeMin = 1.0f; e.lifetimeMax = 1.6f;
	e.sizeMin = 0.15f; e.sizeMax = 0.3f;
	e.endSizeRatio = 0.6f;
	e.startColor = { 0.75f, 0.7f, 0.65f, 1.0f };
	e.endColor = { 0.75f, 0.7f, 0.65f, 0.0f };
	e.acceleration = { 0.0f, -9.8f, 0.0f };
	e.drag = 0.3f;
	e.rotationJitter = { kPi, kPi, kPi };
	e.angularVelocityMin = { -6.0f, -6.0f, -6.0f };
	e.angularVelocityMax = { 6.0f, 6.0f, 6.0f };
	return t;
}

} // namespace ParticleTemplates

} // namespace Engine
