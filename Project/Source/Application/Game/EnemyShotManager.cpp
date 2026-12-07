#include "EnemyShotManager.h"
#include <cmath>
#include "CombatMath.h"
#include "../../Engine/DebugTools/DebugDraw.h"

using namespace Engine;

namespace Shooter {

namespace {

const Vector4 kShotColor = { 1.0f, 0.5f, 0.1f, 1.0f };        // 撃ったばかり: 橙
const Vector4 kBouncedColor = { 1.0f, 0.2f, 0.12f, 1.0f };    // 跳ね返ったあと: 赤（跳ね返りを使い切ったことが分かるように）
const Vector4 kShotRimColor = { 1.0f, 0.92f, 0.7f, 1.0f };    // 縁の光: 白に近い黄
constexpr float kShotRimStrength = 1.4f;
constexpr float kShotRimPower = 2.0f;
constexpr float kPulseSpeed = 18.0f;  // 明滅の速さ（ラジアン/秒。自機の弾と見分けやすいよう、速く脈打つ）
constexpr float kPulseAmount = 0.12f; // 明滅で、大きさが変わる割合

} // namespace

void EnemyShotManager::Initialize(AssetFactory* assetFactory, size_t capacity, const GameParams* params) {
	params_ = params;
	auto sphere = assetFactory->CreatePrimitiveModelData(PrimitiveType::kSphere);
	pool_ = std::make_unique<ObjectPool<Shot>>(capacity, [&](size_t) {
		Shot shot;
		shot.model = assetFactory->CreateModelInstance(sphere);
		// 光を受けず、色のまま明るく見せ、縁を白く光らせる
		shot.model->GetMaterial().SetEnableLighting(false);
		shot.model->GetMaterial().SetRim(kShotRimColor, kShotRimStrength, kShotRimPower);
		return shot;
	});
}

RicochetParams EnemyShotManager::GetRicochet() const {
	const EnemyParams& enemy = params_->enemy;
	RicochetParams ricochet;
	ricochet.maxBounces = enemy.turretShotBounces;
	ricochet.lifetime = enemy.turretShotLifetime;
	ricochet.baseRadius = enemy.turretShotRadius;
	ricochet.radiusPerBounce = 0.0f;
	ricochet.speedPerBounce = 0.0f;
	return ricochet;
}

void EnemyShotManager::Fire(const EnemyShotRequest& request, FeedbackQueue& feedback) {
	Shot* shot = pool_->Acquire();
	if (!shot) {
		return;
	}
	shot->state.position = request.origin;
	shot->state.velocity = request.direction * params_->enemy.turretShotSpeed;
	shot->state.lifeRemaining = params_->enemy.turretShotLifetime;
	shot->state.bounces = 0;
	SyncModel(*shot);
	feedback.Push(FeedbackType::kEnemyFired, request.origin, request.direction);
}

bool EnemyShotManager::Update(float deltaTime, const std::array<AABB, 4>& walls, const Capsule& playerCapsule, bool playerHittable, FeedbackQueue& feedback) {
	time_ += deltaTime;
	const RicochetParams ricochet = GetRicochet();
	bool hitPlayer = false;
	for (Shot& shot : *pool_) {
		const RicochetStepResult step = AdvanceRicochetBullet(shot.state, deltaTime, walls.data(), walls.size(), ricochet);

		// 飛んだ区間ごとに、前から順に、自機との当たりを調べる（跳ね返る前に当たっていれば、そこで消える）
		bool consumed = false;
		for (int i = 0; i < step.legCount && !consumed; ++i) {
			const BulletLeg& leg = step.legs[static_cast<size_t>(i)];
			float t = 0.0f;
			if (playerHittable && BulletHitsCapsule(Segment3D{ leg.start, leg.end }, ricochet.baseRadius, playerCapsule, &t)) {
				hitPlayer = true;
				consumed = true;
				break;
			}
			if (leg.endType == BulletLegEnd::kBounced) {
				feedback.Push(FeedbackType::kEnemyShotBounced, leg.end, leg.wallNormal);
			} else if (leg.endType == BulletLegEnd::kWallStopped) {
				feedback.Push(FeedbackType::kEnemyShotVanished, leg.end, leg.wallNormal);
			}
		}
		if (consumed || !step.alive) {
			if (!consumed && shot.state.lifeRemaining <= 0.0f) {
				feedback.Push(FeedbackType::kEnemyShotVanished, shot.state.position); // 寿命が尽きた
			}
			pool_->Release(&shot); // 走査中に返却してよい
			continue;
		}
		SyncModel(shot);
	}
	return hitPlayer;
}

void EnemyShotManager::SyncModel(Shot& shot) const {
	const float pulse = 1.0f + kPulseAmount * std::sin(time_ * kPulseSpeed);
	const float diameter = params_->enemy.turretShotRadius * 2.0f * pulse;
	shot.model->GetScale() = Vector3{ diameter, diameter, diameter };
	shot.model->GetTranslate() = shot.state.position;
	shot.model->SetColor(shot.state.bounces > 0 ? kBouncedColor : kShotColor);
}

void EnemyShotManager::Draw(const Matrix4x4& viewProjection) {
	for (Shot& shot : *pool_) {
		shot.model->Draw(viewProjection);
	}
}

void EnemyShotManager::DrawDebug(DebugDraw& debugDraw) const {
	for (const Shot& shot : *pool_) {
		debugDraw.Draw(Sphere{ shot.state.position, params_->enemy.turretShotRadius }, DebugColor::kYellow, 8);
	}
}

void EnemyShotManager::DestroyAll(FeedbackQueue& feedback) {
	for (const Shot& shot : *pool_) {
		feedback.Push(FeedbackType::kEnemyShotVanished, shot.state.position);
	}
	pool_->ReleaseAll();
}

void EnemyShotManager::Clear() {
	if (pool_) {
		pool_->ReleaseAll();
	}
}

} // namespace Shooter
