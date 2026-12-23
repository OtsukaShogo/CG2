#include "EffectTemplates.h"
#include <algorithm>
#include <array>
#include <cstdint>

#include "FeedbackSpec.h"
#include "3D/ParticleTemplates.h"
#include "Math/MathUtil.h"

using namespace Engine;

namespace Shooter {

namespace {

// 同時に存在できる粒の最大数。撃破の爆発が重なっても、足りる量
constexpr uint32_t kParticleCapacity = 2048;

constexpr size_t kEffectCount = static_cast<size_t>(EffectId::kEnemyShotPuff) + 1;

Vector4 WithAlpha(const Vector4& color, float alpha) {
	return Vector4{ color.x, color.y, color.z, alpha };
}

// 2つの色の間（t=0 で a、t=1 で b）
Vector4 MixColor(const Vector4& a, const Vector4& b, float t) {
	return Vector4{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

// 演出1種類分のテンプレート（段階0）を作る。エンジンの標準テンプレートを土台にし、このゲームの見た目に合わせて数値を変える
EffectTemplate MakeTemplate(EffectId id) {
	EffectTemplate t;
	EmitSettings& b = t.emit;

	switch (id) {
	case EffectId::kNone:
		b.count = 0;
		break;

	// ---- 火の粉（Spark）が土台: 向きを持って、短く鋭く散る ----
	case EffectId::kMuzzleFlash: // 前へ、短く鋭く飛ぶ、白から青の閃光
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kForward;
		b.count = 14;
		b.speedMin = 3.0f; b.speedMax = 10.0f;
		b.lifetimeMin = 0.08f; b.lifetimeMax = 0.18f;
		b.sizeMin = 0.26f; b.sizeMax = 0.46f;
		b.endSizeRatio = 0.2f;
		b.startColor = { 0.85f, 0.95f, 1.0f, 1.0f };
		b.endColor = { 0.25f, 0.45f, 1.0f, 0.0f };
		b.spreadAngle = ToRadians(35.0f);
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 0.0f;
		break;

	case EffectId::kBulletImpact: // 壁の面から、跳ね返るように、落ちながら散る火花
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kForward;
		b.count = 22;
		b.speedMin = 3.0f; b.speedMax = 9.0f;
		b.lifetimeMin = 0.15f; b.lifetimeMax = 0.32f;
		b.sizeMin = 0.2f; b.sizeMax = 0.36f;
		b.endSizeRatio = 0.0f;
		b.startColor = { 0.8f, 0.92f, 1.0f, 1.0f };
		b.endColor = { 0.2f, 0.45f, 1.0f, 0.0f };
		b.spreadAngle = ToRadians(70.0f);
		b.acceleration = { 0.0f, -7.0f, 0.0f };
		b.drag = 0.0f;
		break;

	case EffectId::kBounceSpark: // 壁の面から、勢いよく散る火花（色と、段階による変化は ApplyRicochetLevel）
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kForward;
		b.count = 24;
		b.speedMin = 3.0f; b.speedMax = 9.0f;
		b.lifetimeMin = 0.15f; b.lifetimeMax = 0.3f;
		b.sizeMin = 0.24f; b.sizeMax = 0.42f;
		b.endSizeRatio = 0.0f;
		b.spreadAngle = ToRadians(75.0f);
		b.acceleration = { 0.0f, -6.0f, 0.0f };
		b.drag = 0.0f;
		break;

	case EffectId::kRecallSpark: // 自機の向きへ、跳弾の色で、細く散る（色と、段階による変化は ApplyRicochetLevel）
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kForward;
		b.count = 18;
		b.speedMin = 4.0f; b.speedMax = 10.0f;
		b.lifetimeMin = 0.12f; b.lifetimeMax = 0.28f;
		b.sizeMin = 0.22f; b.sizeMax = 0.4f;
		b.endSizeRatio = 0.0f;
		b.spreadAngle = ToRadians(30.0f);
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 2.0f;
		break;

	case EffectId::kEnemyHit: // 弾が来た側へ、跳ね返る白い火花（終わりの色と、段階による変化は ApplyRicochetLevel）
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kReverse;
		b.count = 20;
		b.speedMin = 3.0f; b.speedMax = 7.0f;
		b.lifetimeMin = 0.15f; b.lifetimeMax = 0.3f;
		b.sizeMin = 0.22f; b.sizeMax = 0.42f;
		b.endSizeRatio = 0.0f;
		b.startColor = { 0.95f, 0.98f, 1.0f, 1.0f };
		b.spreadAngle = ToRadians(55.0f);
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 3.0f;
		break;

	case EffectId::kEnemyMuzzle: // 前へ、短く飛ぶ、橙の閃光（撃たれたことが分かるように）
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kForward;
		b.count = 16;
		b.speedMin = 2.0f; b.speedMax = 7.0f;
		b.lifetimeMin = 0.1f; b.lifetimeMax = 0.22f;
		b.sizeMin = 0.3f; b.sizeMax = 0.5f;
		b.endSizeRatio = 0.2f;
		b.startColor = { 1.0f, 0.75f, 0.35f, 1.0f };
		b.endColor = { 1.0f, 0.3f, 0.05f, 0.0f };
		b.spreadAngle = ToRadians(40.0f);
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 0.0f;
		break;

	case EffectId::kEnemyShotSpark: // 壁の面から、跳ね返るように散る、赤みの橙の火花
		b = ParticleTemplates::Spark().emit;
		t.direction = EffectDirection::kForward;
		b.count = 14;
		b.speedMin = 2.0f; b.speedMax = 6.0f;
		b.lifetimeMin = 0.12f; b.lifetimeMax = 0.25f;
		b.sizeMin = 0.18f; b.sizeMax = 0.32f;
		b.endSizeRatio = 0.0f;
		b.startColor = { 1.0f, 0.6f, 0.25f, 1.0f };
		b.endColor = { 1.0f, 0.15f, 0.05f, 0.0f };
		b.spreadAngle = ToRadians(70.0f);
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 0.0f;
		break;

	// ---- 爆発（Explosion）が土台: 全方向へ、大きく広がる ----
	case EffectId::kEnemyKill: // 全方向へ、大きく散る、橙から赤の爆発
		b = ParticleTemplates::Explosion().emit;
		b.count = 40;
		b.speedMin = 2.0f; b.speedMax = 8.0f;
		b.lifetimeMin = 0.35f; b.lifetimeMax = 0.7f;
		b.sizeMin = 0.4f; b.sizeMax = 0.8f;
		b.endSizeRatio = 0.25f;
		b.startColor = { 1.0f, 0.6f, 0.2f, 1.0f };
		b.endColor = { 0.8f, 0.1f, 0.05f, 0.0f };
		b.positionJitter = { 0.15f, 0.2f, 0.15f };
		b.acceleration = { 0.0f, -3.0f, 0.0f };
		b.drag = 2.0f;
		break;

	case EffectId::kPlayerHit: // 自機の周りに、赤く広がる
		b = ParticleTemplates::Explosion().emit;
		b.count = 36;
		b.speedMin = 3.0f; b.speedMax = 8.0f;
		b.lifetimeMin = 0.3f; b.lifetimeMax = 0.55f;
		b.sizeMin = 0.5f; b.sizeMax = 0.95f;
		b.endSizeRatio = 0.2f;
		b.startColor = { 1.0f, 0.55f, 0.45f, 1.0f };
		b.endColor = { 1.0f, 0.15f, 0.1f, 0.0f };
		b.positionJitter = { 0.0f, 0.0f, 0.0f };
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 2.5f;
		break;

	case EffectId::kPlayerDeath: // 自機の色（青白）の、大きな爆発
		b = ParticleTemplates::Explosion().emit;
		b.count = 70;
		b.speedMin = 3.0f; b.speedMax = 11.0f;
		b.lifetimeMin = 0.6f; b.lifetimeMax = 1.1f;
		b.sizeMin = 0.45f; b.sizeMax = 0.9f;
		b.endSizeRatio = 0.2f;
		b.startColor = { 0.85f, 0.95f, 1.0f, 1.0f };
		b.endColor = { 0.3f, 0.5f, 1.0f, 0.0f };
		b.positionJitter = { 0.25f, 0.4f, 0.25f };
		b.acceleration = { 0.0f, -2.0f, 0.0f };
		b.drag = 1.8f;
		break;

	case EffectId::kPhaseClear: // 自機の周りに、金色の光が、大きく、ゆっくり広がる
		b = ParticleTemplates::Explosion().emit;
		b.count = 90;
		b.speedMin = 4.0f; b.speedMax = 14.0f;
		b.lifetimeMin = 0.6f; b.lifetimeMax = 1.2f;
		b.sizeMin = 0.4f; b.sizeMax = 0.9f;
		b.endSizeRatio = 0.3f;
		b.startColor = { 1.0f, 0.95f, 0.6f, 1.0f };
		b.endColor = { 1.0f, 0.65f, 0.1f, 0.0f };
		b.positionJitter = { 0.3f, 0.5f, 0.3f };
		b.acceleration = { 0.0f, 0.0f, 0.0f };
		b.drag = 2.2f;
		break;

	// ---- 1から作ったもの: その場に残る・ふわっと広がる光 ----
	case EffectId::kBulletTrail: // その場に残る、小さな光（飛んだあとに、長く尾を引く）
		b.count = 8;
		b.speedMin = 0.0f; b.speedMax = 0.8f;
		b.positionJitter = { 0.06f, 0.06f, 0.06f };
		b.lifetimeMin = 0.25f; b.lifetimeMax = 0.42f;
		b.sizeMin = 0.28f; b.sizeMax = 0.36f;
		b.endSizeRatio = 0.0f;
		b.startColor = { 0.45f, 0.6f, 1.0f, 0.8f };
		b.endColor = { 0.1f, 0.2f, 0.8f, 0.0f };
		break;

	case EffectId::kBulletGlow: // 弾の輪郭に、薄くにじむ光（毎フレーム、ごく短い寿命で重ねる。色は ApplyRicochetLevel）。
		// 大きさは、半径1の弾に対する値（出来事の scale に、弾の半径を入れて掛ける）。
		// 弾の直径の 1.5 倍ほどに抑え、球の輪郭と陰影が、光に隠れないようにする
		b.count = 2;
		b.speedMin = 0.0f; b.speedMax = 0.1f;
		b.lifetimeMin = 0.05f; b.lifetimeMax = 0.08f;
		b.sizeMin = 2.8f; b.sizeMax = 3.2f;
		b.endSizeRatio = 0.85f;
		break;

	case EffectId::kCatchFlash: // 自機の周りに、跳弾の色で、小さく広がる（色は ApplyRicochetLevel）
		b.count = 26;
		b.speedMin = 2.0f; b.speedMax = 6.0f;
		b.lifetimeMin = 0.15f; b.lifetimeMax = 0.35f;
		b.sizeMin = 0.25f; b.sizeMax = 0.5f;
		b.endSizeRatio = 0.0f;
		b.drag = 3.0f;
		break;

	case EffectId::kStopPuff: // その場で、跳弾の色の光が、ゆっくり広がって消える（色は ApplyRicochetLevel）
		b.count = 20;
		b.speedMin = 0.5f; b.speedMax = 2.5f;
		b.lifetimeMin = 0.3f; b.lifetimeMax = 0.6f;
		b.sizeMin = 0.3f; b.sizeMax = 0.55f;
		b.endSizeRatio = 0.2f;
		b.drag = 2.0f;
		break;

	case EffectId::kEnemyShotPuff: // その場で、橙の光が、小さく広がって消える
		b.count = 12;
		b.speedMin = 0.5f; b.speedMax = 2.0f;
		b.lifetimeMin = 0.2f; b.lifetimeMax = 0.4f;
		b.sizeMin = 0.25f; b.sizeMax = 0.45f;
		b.endSizeRatio = 0.2f;
		b.startColor = { 1.0f, 0.55f, 0.15f, 0.9f };
		b.endColor = { 1.0f, 0.2f, 0.05f, 0.0f };
		b.drag = 2.5f;
		break;
	}

	ApplyRicochetLevel(id, 0, b); // 跳弾の色を使う演出は、段階 0 の色にしておく
	return t;
}

} // namespace

ParticleAppearance GetEffectAppearance() {
	ParticleAppearance appearance;
	appearance.textureFilePath = "Resource/circle.png"; // 丸いぼかし
	appearance.blendMode = BlendMode::kAdd;             // 火花や爆発は、重なるほど明るくなる
	appearance.capacity = kParticleCapacity;
	return appearance;
}

const EffectTemplate& GetEffectTemplate(EffectId id) {
	static const std::array<EffectTemplate, kEffectCount> kTemplates = [] {
		std::array<EffectTemplate, kEffectCount> templates{};
		for (size_t i = 0; i < kEffectCount; ++i) {
			templates[i] = MakeTemplate(static_cast<EffectId>(i));
		}
		return templates;
	}();
	const size_t index = static_cast<size_t>(id);
	return kTemplates[index < kEffectCount ? index : 0];
}

void ApplyRicochetLevel(EffectId id, int level, EmitSettings& b) {
	level = (std::max)(level, 0);
	const float grow = static_cast<float>(level); // 段階ぶん、大きく・多くする
	const Vector4 tint = GetRicochetColor(level);
	const Vector4 white = { 1.0f, 1.0f, 1.0f, 1.0f };

	switch (id) {
	case EffectId::kBulletTrail:
		if (level > 0) {
			// 跳ね返った弾は、太く、跳弾の色の尾を引く
			b.sizeMin *= 1.0f + 0.4f * grow;
			b.sizeMax *= 1.0f + 0.4f * grow;
			b.lifetimeMax += 0.06f * grow;
			b.startColor = WithAlpha(tint, 0.85f);
			b.endColor = WithAlpha(MixColor(tint, Vector4{ 0.0f, 0.05f, 0.35f, 1.0f }, 0.5f), 0.0f); // 暗い紺へ消える
		}
		break;

	case EffectId::kBulletGlow:
		b.startColor = WithAlpha(tint, 0.25f);
		b.endColor = WithAlpha(tint, 0.0f);
		break;

	case EffectId::kBounceSpark: // 段階が上がるほど、多く・大きく・跳弾の色になる
		b.count += 12 * static_cast<uint32_t>(level);
		b.speedMax += 2.0f * grow;
		b.lifetimeMax += 0.06f * grow;
		b.sizeMin += 0.06f * grow;
		b.sizeMax += 0.1f * grow;
		b.startColor = MixColor(Vector4{ 0.95f, 0.98f, 1.0f, 1.0f }, tint, 0.5f); // 芯は白く、散りながら跳弾の色へ
		b.endColor = WithAlpha(tint, 0.0f);
		break;

	case EffectId::kRecallSpark:
		b.count += 4 * static_cast<uint32_t>(level);
		b.sizeMax += 0.05f * grow;
		b.startColor = MixColor(white, tint, 0.4f);
		b.endColor = WithAlpha(tint, 0.0f);
		break;

	case EffectId::kCatchFlash:
		b.startColor = MixColor(white, tint, 0.5f);
		b.endColor = WithAlpha(tint, 0.0f);
		break;

	case EffectId::kStopPuff:
		b.startColor = WithAlpha(tint, 0.9f);
		b.endColor = WithAlpha(tint, 0.0f);
		break;

	case EffectId::kEnemyHit:
		b.endColor = WithAlpha(tint, 0.0f); // 白から、当たった弾の色へ
		if (level > 0) {
			// 跳弾が当たったときは、威力に合わせて、派手に散る
			b.count += 12 * static_cast<uint32_t>(level);
			b.speedMax += 2.0f * grow;
			b.sizeMax *= 1.0f + 0.3f * grow;
		}
		break;

	default:
		break; // 段階で変わらない演出
	}
}

EmitSettings MakeBurst(EffectId id, const Vector3& direction, int level) {
	const EffectTemplate& t = GetEffectTemplate(id);
	EmitSettings settings = t.emit;
	switch (t.direction) {
	case EffectDirection::kForward:
		settings.direction = direction;
		break;
	case EffectDirection::kReverse:
		settings.direction = Vector3{ -direction.x, -direction.y, -direction.z };
		break;
	case EffectDirection::kNone:
		break;
	}
	ApplyRicochetLevel(id, level, settings);
	return settings;
}

} // namespace Shooter
