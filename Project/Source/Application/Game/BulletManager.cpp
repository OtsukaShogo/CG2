#include "BulletManager.h"
#include <cmath>
#include "EnemyManager.h"
#include "FeedbackSpec.h"
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"

using namespace Engine;

namespace Shooter {

namespace {

constexpr float kRestPulseSpeed = 7.0f;  // 回収待ちの弾が、明滅する速さ（ラジアン/秒）

// 弾の見た目の方式。true: 縁だけが光る殻（中は暗く、輪郭だけが跳弾の段階の色で光る。ワイヤーフレームのような軽さ）。
// false: 陰影と艶のある球に、縁の光を足す（中まで光る、重みのある球）
constexpr bool kBulletShellStyle = true;

// 縁だけが光る殻
constexpr float kShellCoreBrightness = 0.12f; // 中の明るさ（段階の色に掛ける。暗いほど、縁が際立つ）
constexpr float kShellRimStrength = 2.4f;     // 縁の光の強さ
constexpr float kShellRimPower = 2.5f;        // 縁の光の鋭さ（大きいほど、細い縁だけが光る）

// 陰影と艶のある球
constexpr float kBulletShininess = 60.0f;  // 光沢（大きいほど、ハイライトが小さく鋭い）
constexpr float kBulletBrightness = 1.35f; // 色を明るくする倍率（光を受けると陰の側が暗くなるので、ネオンの明るさを保つ）
constexpr float kBulletRimStrength = 1.6f; // 縁の光の強さ
constexpr float kBulletRimPower = 2.2f;    // 縁の光の鋭さ

constexpr float kRimStrength = kBulletShellStyle ? kShellRimStrength : kBulletRimStrength;
constexpr float kRimPower = kBulletShellStyle ? kShellRimPower : kBulletRimPower;

// 弾の本体の色（殻なら暗く落とし、球なら、光を受けても明るく見えるように持ち上げる）
Vector4 BulletColor(const Vector4& color) {
	const float k = kBulletShellStyle ? kShellCoreBrightness : kBulletBrightness;
	return Vector4{ color.x * k, color.y * k, color.z * k, 1.0f };
}
constexpr float kRestPulseScale = 0.2f;  // 回収待ちの弾の、大きさの揺れ幅（割合）

// 軌跡を出す位置: 弾の後ろの端（弾の中心に出すと、殻の中が光って見えるので、外へずらす）
Vector3 TrailPoint(const BulletState& state, const RicochetParams& ricochet) {
	return state.position - Normalize(state.velocity) * BulletRadiusAt(ricochet, state.bounces);
}

// 区間を飛んでいた向き（長さ1）。長さ0の区間（壁に張り付いて止まった場合など）は、今の速度の向き
Vector3 LegDirection(const BulletLeg& leg, const Vector3& velocity) {
	const Vector3 direction = Normalize(leg.end - leg.start);
	return LengthSquared(direction) > 0.0f ? direction : Normalize(velocity);
}

} // namespace

void BulletManager::Initialize(AssetFactory* assetFactory, size_t capacity, const GameParams* params) {
	params_ = params;
	auto sphere = assetFactory->CreatePrimitiveModelData(PrimitiveType::kSphere);
	pool_ = std::make_unique<ObjectPool<Bullet>>(capacity, [&](size_t) {
		Bullet bullet;
		bullet.model = assetFactory->CreateModelInstance(sphere);
		// 殻: 光を受けず（陰影も艶も出さず）、縁の光だけで形を見せる。
		// 球: 光を受けて、陰影と艶のハイライトで、立体感を出す（大きさと色は、撃つときに、跳弾の段階に合わせる）
		bullet.model->GetMaterial().SetEnableLighting(!kBulletShellStyle);
		bullet.model->GetMaterial().GetShininess() = kBulletShininess;
		return bullet;
	});
}

RicochetParams BulletManager::GetRicochet() const {
	const ShotParams& shot = params_->shot;
	RicochetParams ricochet;
	ricochet.maxBounces = shot.maxBounces;
	ricochet.lifetime = shot.bulletLifetime;
	ricochet.baseRadius = shot.bulletRadius;
	ricochet.radiusPerBounce = shot.radiusPerBounce;
	ricochet.baseDamage = shot.damage;
	ricochet.damagePerBounce = shot.damagePerBounce;
	ricochet.pierceAfterBounces = shot.pierceAfterBounces;
	ricochet.speedPerBounce = shot.speedPerBounce;
	return ricochet;
}

bool BulletManager::HasRestingBullets() const {
	for (const Bullet& bullet : *pool_) {
		if (bullet.resting) {
			return true;
		}
	}
	return false;
}

bool BulletManager::HasReturningBullets() const {
	for (const Bullet& bullet : *pool_) {
		if (bullet.returning) {
			return true;
		}
	}
	return false;
}

bool BulletManager::HasOutgoingBullets() const {
	for (const Bullet& bullet : *pool_) {
		if (!bullet.returning) {
			return true;
		}
	}
	return false;
}

int BulletManager::Recall(const Vector3& target, FeedbackQueue& feedback) {
	int count = 0;
	for (Bullet& bullet : *pool_) {
		if (bullet.returning) {
			continue;
		}
		bullet.returning = true;
		bullet.resting = false; // 止まっていた弾も、当たり判定が戻る（威力は、跳ね返った回数のまま）
		bullet.pierced.Clear(); // 戻り道では、行きに当たった敵にも、もう一度当たる
		feedback.Push(FeedbackType::kBulletRecalled, bullet.state.position, Normalize(target - bullet.state.position), bullet.state.bounces);
		++count;
	}
	return count;
}

bool BulletManager::HitEnemiesAlong(Bullet& bullet, const Segment3D& path, int bounces, bool pierces, const Vector3& direction,
	const RicochetParams& ricochet, EnemyManager& enemies, FeedbackQueue& feedback) {
	const float radius = BulletRadiusAt(ricochet, bounces);
	const int damage = BulletDamageAt(ricochet, bounces);
	EnemyManager::BulletHit hit;
	for (int count = 0; count < PierceMemory::kCapacity; ++count) { // 覚えられる数まで（敵が多すぎても、止まらなくならないように）
		if (!enemies.TryHitByBullet(path, radius, damage, pierces ? &bullet.pierced : nullptr, &hit)) {
			break;
		}
		feedback.Push(FeedbackType::kEnemyHit, hit.hitPoint, direction, bounces);
		if (hit.killed) {
			feedback.Push(FeedbackType::kEnemyKilled, hit.enemyPosition + Vector3{ 0.0f, Config::kEnemyHeight * 0.5f, 0.0f }, Vector3{ 0.0f, 0.0f, 0.0f }, 0, hit.enemySize);
		}
		if (!pierces) {
			return true; // 貫通しない弾は、最初に当たった敵で消える
		}
		bullet.pierced.Add(hit.enemyId);
	}
	return false;
}

int BulletManager::GetAvailableShots() const {
	const int active = static_cast<int>(GetActiveCount());
	return params_->shot.maxBullets > active ? params_->shot.maxBullets - active : 0;
}

void BulletManager::SyncModel(Bullet& bullet, const RicochetParams& ricochet) {
	bullet.model->GetTranslate() = bullet.state.position;
	// 球の基準サイズは半径1なので、その段階の半径に合わせる（調整で半径を変えても、すぐに見た目に出るよう、毎回合わせる）
	const float scale = BulletRadiusAt(ricochet, bullet.state.bounces);
	if (bullet.resting) {
		// 回収待ち: 大きさが脈打ち、白っぽく明滅する（呼び戻せることが、ひと目で分かるように）
		const float pulse = 0.5f + 0.5f * std::sin(bullet.restTime * kRestPulseSpeed);
		const float restScale = scale * (1.0f + kRestPulseScale * pulse);
		bullet.model->GetScale() = Vector3{ restScale, restScale, restScale };
		const Vector4 color = GetRicochetColor(bullet.state.bounces);
		const float white = 0.5f * pulse;
		const Vector4 pulsed = Vector4{ color.x + (1.0f - color.x) * white, color.y + (1.0f - color.y) * white, color.z + (1.0f - color.z) * white, 1.0f };
		bullet.model->SetColor(BulletColor(pulsed));
		bullet.model->GetMaterial().SetRim(pulsed, kRimStrength * (0.6f + 0.4f * pulse), kRimPower); // 縁の光も、明滅に合わせる
		bullet.shownBounces = -1; // 呼び戻したら、元の色に戻す
		return;
	}
	bullet.model->GetScale() = Vector3{ scale, scale, scale };
	if (bullet.shownBounces == bullet.state.bounces) {
		return; // 段階が変わっていなければ、色は、そのまま
	}
	bullet.shownBounces = bullet.state.bounces;
	bullet.model->SetColor(BulletColor(GetRicochetColor(bullet.state.bounces)));
	bullet.model->GetMaterial().SetRim(GetRicochetColor(bullet.state.bounces), kRimStrength, kRimPower); // 縁は、跳弾の段階の色で光る
}

bool BulletManager::Fire(const Vector3& position, const Vector3& direction, FeedbackQueue& feedback) {
	if (GetAvailableShots() <= 0) {
		return false; // 同時に飛べる数に達している（飛んでいる弾が消えるまで、撃てない）
	}
	Bullet* bullet = pool_->Acquire();
	if (!bullet) {
		return false; // プールが満杯（同時に飛べる数は、プールの容量以下に収めてある）
	}
	// プールのオブジェクトには、前回の状態が残っているので、すべて設定し直す
	bullet->state.position = position;
	const RicochetParams ricochet = GetRicochet();
	bullet->state.velocity = direction * params_->shot.bulletSpeed;
	bullet->state.lifeRemaining = ricochet.lifetime;
	bullet->state.bounces = 0;
	bullet->trailTimer = 0.0f;
	bullet->shownBounces = -1; // 前回の弾の見た目が残っているので、必ず合わせ直す
	bullet->pierced.Clear();
	bullet->returning = false;
	bullet->resting = false;
	bullet->restTime = 0.0f;
	SyncModel(*bullet, ricochet);

	// 銃口の閃光と、発射音
	feedback.Push(FeedbackType::kBulletFired, position, direction);
	return true;
}

void BulletManager::Update(float deltaTime, const std::array<AABB, 4>& walls, EnemyManager& enemies, FeedbackQueue& feedback, const Vector3& recallTarget) {
	const RicochetParams ricochet = GetRicochet();
	// 走査しながら返却してよい
	for (Bullet& bullet : *pool_) {
		// 弾の周りの光（前のフレームの位置に出す。動いた先には、次のフレームで出るので、ずれは見えない）。
		// 殻のときは出さない（中心ほど明るい光なので、暗くした殻の中を埋めてしまう。縁の光が、その代わり）
		if (!kBulletShellStyle) {
			feedback.Push(FeedbackType::kBulletGlow, bullet.state.position, Vector3{ 0.0f, 0.0f, 0.0f }, bullet.state.bounces, BulletRadiusAt(ricochet, bullet.state.bounces));
		}

		if (bullet.returning) {
			// 呼び戻した弾: 壁を通り抜けて、自機へまっすぐ戻る。戻り道の敵には、いつも貫通して当たる
			const float catchRadius = Config::kPlayerRadius + BulletRadiusAt(ricochet, bullet.state.bounces) + Config::kRecallCatchMargin;
			const RecallStepResult recall = AdvanceRecalledBullet(bullet.state, deltaTime, recallTarget, params_->shot.recallSpeed, catchRadius);
			HitEnemiesAlong(bullet, Segment3D{ recall.start, recall.end }, bullet.state.bounces, true, Normalize(bullet.state.velocity), ricochet, enemies, feedback);
			if (recall.caught) {
				feedback.Push(FeedbackType::kBulletCaught, recallTarget, Vector3{ 0.0f, 0.0f, 0.0f }, bullet.state.bounces);
				pool_->Release(&bullet);
				continue;
			}
			SyncModel(bullet, ricochet);
			bullet.trailTimer += deltaTime;
			if (bullet.trailTimer >= Config::kBulletTrailInterval) {
				bullet.trailTimer = 0.0f;
				feedback.Push(FeedbackType::kBulletTrail, TrailPoint(bullet.state, ricochet), Normalize(bullet.state.velocity), bullet.state.bounces);
			}
			continue;
		}

		if (bullet.resting) {
			// 回収待ち: 動かず、敵にも当たらず、寿命もない（呼び戻されるまで、そこで待つ）
			bullet.restTime += deltaTime;
			SyncModel(bullet, ricochet);
			continue;
		}

		const RicochetStepResult step = AdvanceRicochetBullet(bullet.state, deltaTime, walls.data(), walls.size(), ricochet);

		// このフレームに飛んだ区間を、前から順に調べる。貫通しない弾が敵に当たったら、そこで弾は消えるので、
		// それより後の区間（跳ね返った先）は、なかったことになる
		bool hitEnemy = false;
		for (int i = 0; i < step.legCount; ++i) {
			const BulletLeg& leg = step.legs[i];
			const Vector3 direction = LegDirection(leg, bullet.state.velocity);

			// 敵への命中: その区間を飛んでいたときの、大きさ・威力で調べる（跳ね返った弾ほど、当たりやすく、強い）
			hitEnemy = HitEnemiesAlong(bullet, Segment3D{ leg.start, leg.end }, leg.bounces, BulletPiercesAt(ricochet, leg.bounces), direction, ricochet, enemies, feedback);
			if (hitEnemy) {
				break;
			}

			if (leg.endType == BulletLegEnd::kBounced) {
				feedback.Push(FeedbackType::kBulletBounced, leg.end, leg.wallNormal, leg.bounces + 1);
				bullet.pierced.Clear(); // 跳ね返って戻ってきた弾は、同じ敵に、もう一度当たる
			} else if (leg.endType == BulletLegEnd::kWallStopped) {
				feedback.Push(FeedbackType::kBulletHitWall, leg.end, leg.wallNormal);
			}
		}

		if (hitEnemy) {
			pool_->Release(&bullet); // 貫通しない弾が、敵に当たった
			continue;
		}
		if (!step.alive) {
			// 跳ね返りを使い切って壁に当たった・寿命が尽きた: 消さずに、速さを失って、その場で回収待ちにする
			bullet.resting = true;
			bullet.restTime = 0.0f;
			bullet.state.velocity = Vector3{ 0.0f, 0.0f, 0.0f };
			feedback.Push(FeedbackType::kBulletStopped, bullet.state.position, Vector3{ 0.0f, 0.0f, 0.0f }, bullet.state.bounces);
			SyncModel(bullet, ricochet);
			continue;
		}

		SyncModel(bullet, ricochet);

		// 飛んでいる間、一定の間隔で、軌跡を残す（跳ね返った弾ほど、太く、跳弾の色になる）
		bullet.trailTimer += deltaTime;
		if (bullet.trailTimer >= Config::kBulletTrailInterval) {
			bullet.trailTimer = 0.0f;
			feedback.Push(FeedbackType::kBulletTrail, TrailPoint(bullet.state, ricochet), Normalize(bullet.state.velocity), bullet.state.bounces);
		}
	}
}

void BulletManager::Draw(const Matrix4x4& viewProjection) {
	for (Bullet& bullet : *pool_) {
		bullet.model->Draw(viewProjection);
	}
}

void BulletManager::DrawDebug(DebugDraw& debugDraw) const {
	const RicochetParams ricochet = GetRicochet();
	for (const Bullet& bullet : *pool_) {
		debugDraw.Draw(Sphere{ bullet.state.position, BulletRadiusAt(ricochet, bullet.state.bounces) }, DebugColor::kYellow, 8);
	}
}

void BulletManager::Clear() {
	if (pool_) {
		pool_->ReleaseAll();
	}
}

} // namespace Shooter
