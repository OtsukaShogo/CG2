#include "BulletManager.h"
#include <algorithm>
#include "EnemyManager.h"
#include "FeedbackSpec.h"
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"

using namespace Engine;

namespace Shooter {

namespace {

// 区間を飛んでいた向き（長さ1）。長さ0の区間（壁に張り付いて止まった場合など）は、今の速度の向き
Vector3 LegDirection(const BulletLeg& leg, const Vector3& velocity) {
	const Vector3 direction = Normalize(leg.end - leg.start);
	return LengthSquared(direction) > 0.0f ? direction : Normalize(velocity);
}

} // namespace

void BulletManager::Initialize(AssetFactory* assetFactory, size_t capacity) {
	ricochet_.maxBounces = Config::kBulletMaxBounces;
	ricochet_.lifetime = Config::kBulletLifetime;
	ricochet_.baseRadius = Config::kBulletRadius;
	ricochet_.radiusPerBounce = Config::kBulletRadiusPerBounce;
	ricochet_.baseDamage = Config::kBulletDamage;
	ricochet_.damagePerBounce = Config::kBulletDamagePerBounce;

	auto sphere = assetFactory->CreatePrimitiveModelData(PrimitiveType::kSphere);
	pool_ = std::make_unique<ObjectPool<Bullet>>(capacity, [&](size_t) {
		Bullet bullet;
		bullet.model = assetFactory->CreateModelInstance(sphere);
		// 光を受けず、常に明るく見えるようにする（大きさと色は、撃つときに、跳弾の段階に合わせる）
		bullet.model->GetMaterial().SetEnableLighting(false);
		return bullet;
	});
}

void BulletManager::SetMaxBounces(int maxBounces) {
	ricochet_.maxBounces = (std::max)(maxBounces, 0);
}

void BulletManager::SyncModel(Bullet& bullet) const {
	bullet.model->GetTranslate() = bullet.state.position;
	if (bullet.shownBounces == bullet.state.bounces) {
		return; // 段階が変わっていなければ、大きさ・色は、そのまま
	}
	bullet.shownBounces = bullet.state.bounces;
	// 球の基準サイズは半径1なので、その段階の半径に合わせる
	const float scale = BulletRadiusAt(ricochet_, bullet.state.bounces);
	bullet.model->GetScale() = Vector3{ scale, scale, scale };
	bullet.model->SetColor(GetRicochetColor(bullet.state.bounces));
}

void BulletManager::Fire(const Vector3& position, const Vector3& direction, FeedbackQueue& feedback) {
	Bullet* bullet = pool_->AcquireOrRecycleOldest();
	if (!bullet) {
		return; // 容量0
	}
	// プールのオブジェクトには、前回の状態が残っているので、すべて設定し直す
	bullet->state.position = position;
	bullet->state.velocity = direction * Config::kBulletSpeed;
	bullet->state.lifeRemaining = ricochet_.lifetime;
	bullet->state.bounces = 0;
	bullet->trailTimer = 0.0f;
	bullet->shownBounces = -1; // 前回の弾の見た目が残っているので、必ず合わせ直す
	SyncModel(*bullet);

	// 銃口の閃光と、発射音
	feedback.Push(FeedbackType::kBulletFired, position, direction);
}

void BulletManager::Update(float deltaTime, const std::array<AABB, 4>& walls, EnemyManager& enemies, FeedbackQueue& feedback) {
	// 走査しながら返却してよい
	for (Bullet& bullet : *pool_) {
		const RicochetStepResult step = AdvanceRicochetBullet(bullet.state, deltaTime, walls.data(), walls.size(), ricochet_);

		// このフレームに飛んだ区間を、前から順に調べる。敵に当たったら、そこで弾は消えるので、
		// それより後の区間（跳ね返った先）は、なかったことになる
		bool hitEnemy = false;
		for (int i = 0; i < step.legCount; ++i) {
			const BulletLeg& leg = step.legs[i];
			const Vector3 direction = LegDirection(leg, bullet.state.velocity);

			// 敵への命中: その区間を飛んでいたときの、大きさ・威力で調べる（跳ね返った弾ほど、当たりやすく、強い）
			Vector3 hitPoint;
			Vector3 enemyPosition;
			bool killed = false;
			const float radius = BulletRadiusAt(ricochet_, leg.bounces);
			const int damage = BulletDamageAt(ricochet_, leg.bounces);
			if (enemies.TryHitByBullet(Segment3D{ leg.start, leg.end }, radius, damage, &hitPoint, &killed, &enemyPosition)) {
				feedback.Push(FeedbackType::kEnemyHit, hitPoint, direction, leg.bounces);
				if (killed) {
					feedback.Push(FeedbackType::kEnemyKilled, enemyPosition + Vector3{ 0.0f, Config::kEnemyHeight * 0.5f, 0.0f });
				}
				hitEnemy = true;
				break;
			}

			if (leg.endType == BulletLegEnd::kBounced) {
				feedback.Push(FeedbackType::kBulletBounced, leg.end, leg.wallNormal, leg.bounces + 1);
			} else if (leg.endType == BulletLegEnd::kWallStopped) {
				feedback.Push(FeedbackType::kBulletHitWall, leg.end, leg.wallNormal);
			}
		}

		if (hitEnemy || !step.alive) {
			pool_->Release(&bullet);
			continue;
		}

		SyncModel(bullet);

		// 飛んでいる間、一定の間隔で、軌跡を残す（跳ね返った弾ほど、太く、跳弾の色になる）
		bullet.trailTimer += deltaTime;
		if (bullet.trailTimer >= Config::kBulletTrailInterval) {
			bullet.trailTimer = 0.0f;
			feedback.Push(FeedbackType::kBulletTrail, bullet.state.position, Normalize(bullet.state.velocity), bullet.state.bounces);
		}
	}
}

void BulletManager::Draw(const Matrix4x4& viewProjection) {
	for (Bullet& bullet : *pool_) {
		bullet.model->Draw(viewProjection);
	}
}

void BulletManager::DrawDebug(DebugDraw& debugDraw) const {
	for (const Bullet& bullet : *pool_) {
		debugDraw.Draw(Sphere{ bullet.state.position, BulletRadiusAt(ricochet_, bullet.state.bounces) }, DebugColor::kYellow, 8);
	}
}

void BulletManager::Clear() {
	if (pool_) {
		pool_->ReleaseAll();
	}
}

} // namespace Shooter
