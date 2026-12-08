#include "ShootingMath.h"
#include <algorithm>
#include <cmath>

using namespace Engine;

namespace Shooter {

namespace {

// 跳ね返った弾を、壁から離す、わずかな距離（次の区間の始点が、壁の面にぴったり乗って、また当たらないように）
constexpr float kBounceSeparation = 1e-3f;

// 線分の上で、最も手前で当たる壁を探す。弾の大きさぶん壁を太らせて、点（弾の中心）として調べる
RayHit3D FindNearestWallHit(const Segment3D& path, const AABB* walls, size_t wallCount, float radius) {
	float nearest = 2.0f;
	RayHit3D nearestHit;
	for (size_t i = 0; i < wallCount; ++i) {
		const AABB inflated{ walls[i].min - Vector3{ radius, radius, radius }, walls[i].max + Vector3{ radius, radius, radius } };
		const RayHit3D hit = Raycast(path, inflated);
		if (hit.hit && hit.t < nearest) {
			nearest = hit.t;
			nearestHit = hit;
		}
	}
	return nearestHit;
}

// 点（弾の中心）が、弾の大きさぶん太らせた壁の内側にあれば、水平方向の、最も浅い向きへ押し出す。
// 跳ね返って大きくなった弾が、壁にめり込んだまま、次の区間を始めないようにする。
// 角では、1枚目から押し出した先が、2枚目の内側のことがあるので、もう1度調べる
void PushOutOfWalls(Vector3& point, const AABB* walls, size_t wallCount, float radius) {
	for (int iteration = 0; iteration < 2; ++iteration) {
		bool moved = false;
		for (size_t i = 0; i < wallCount; ++i) {
			const Vector3 lo = walls[i].min - Vector3{ radius, radius, radius };
			const Vector3 hi = walls[i].max + Vector3{ radius, radius, radius };
			const bool inside = point.x > lo.x && point.x < hi.x && point.y > lo.y && point.y < hi.y && point.z > lo.z && point.z < hi.z;
			if (!inside) {
				continue;
			}
			// 4つの側面のうち、最も近い面の外へ（面の上にぴったり乗ると、また当たるので、少し離す）
			const float toMinX = point.x - lo.x;
			const float toMaxX = hi.x - point.x;
			const float toMinZ = point.z - lo.z;
			const float toMaxZ = hi.z - point.z;
			const float nearest = (std::min)((std::min)(toMinX, toMaxX), (std::min)(toMinZ, toMaxZ));
			if (nearest == toMinX) {
				point.x = lo.x - kBounceSeparation;
			} else if (nearest == toMaxX) {
				point.x = hi.x + kBounceSeparation;
			} else if (nearest == toMinZ) {
				point.z = lo.z - kBounceSeparation;
			} else {
				point.z = hi.z + kBounceSeparation;
			}
			moved = true;
		}
		if (!moved) {
			break;
		}
	}
}

} // namespace

Vector3 AimDirectionFromPoint(const Vector3& from, const Vector3& aimPoint, const Vector3& fallback, float minDistance) {
	const float dx = aimPoint.x - from.x;
	const float dz = aimPoint.z - from.z;
	const float distance = std::sqrt(dx * dx + dz * dz);
	if (distance < minDistance || distance < 1e-6f) {
		return fallback;
	}
	return Vector3{ dx / distance, 0.0f, dz / distance };
}

bool IsStickActive(const Vector2& stick, float threshold) {
	return stick.x * stick.x + stick.y * stick.y > threshold * threshold;
}

AimSource ChooseAimSource(AimSource current, bool mouseActive, bool stickActive) {
	if (mouseActive && !stickActive) {
		return AimSource::kMouse;
	}
	if (stickActive && !mouseActive) {
		return AimSource::kGamepad;
	}
	return current;
}

int LayoutDottedLine(const Vector3& from, const Vector3& to, float spacing, float phase, Vector3* outPoints, int maxPoints) {
	const Vector3 delta = to - from;
	const float length = Length(delta);
	if (spacing <= 0.0f || length <= 1e-6f || !outPoints || maxPoints <= 0) {
		return 0;
	}
	const Vector3 direction = delta / length;
	float offset = std::fmod(phase, spacing);
	if (offset < 0.0f) {
		offset += spacing; // 負の phase でも、0〜spacing に収める
	}
	int count = 0;
	for (float distance = offset; distance < length && count < maxPoints; distance += spacing) {
		outPoints[count++] = from + direction * distance;
	}
	return count;
}

int ConsumeShots(float& cooldown, float deltaTime, bool wantsToFire, float interval, int maxShots) {
	cooldown -= deltaTime;
	int shots = 0;
	while (wantsToFire && cooldown <= 0.0f && shots < maxShots) {
		++shots;
		cooldown += interval;
	}
	// 押していない間や、最大数に達したときは、余りを持ち越さない（次に押したとき、すぐ撃てて、まとめて出ない）
	cooldown = (std::max)(cooldown, 0.0f);
	return shots;
}

BulletStepResult AdvanceBullet(BulletState& bullet, float deltaTime, const AABB* walls, size_t wallCount, float radius) {
	BulletStepResult result;
	bullet.lifeRemaining -= deltaTime;

	const Vector3 next = bullet.position + bullet.velocity * deltaTime;
	const RayHit3D nearestHit = FindNearestWallHit(Segment3D{ bullet.position, next }, walls, wallCount, radius);

	if (nearestHit.hit) {
		bullet.position = nearestHit.point;
		result.alive = false;
		result.hitWall = true;
		result.hitPoint = nearestHit.point;
		result.hitNormal = nearestHit.normal;
		return result;
	}

	bullet.position = next;
	result.alive = bullet.lifeRemaining > 0.0f;
	return result;
}

float BulletRadiusAt(const RicochetParams& params, int bounces) {
	return params.baseRadius + params.radiusPerBounce * static_cast<float>((std::max)(bounces, 0));
}

int BulletDamageAt(const RicochetParams& params, int bounces) {
	return params.baseDamage + params.damagePerBounce * (std::max)(bounces, 0);
}

RecallStepResult AdvanceRecalledBullet(BulletState& bullet, float deltaTime, const Vector3& target, float speed, float catchRadius) {
	RecallStepResult result;
	result.start = bullet.position;
	const Vector3 toTarget = target - bullet.position;
	const float distance = Length(toTarget);
	const float step = (std::max)(speed, 0.0f) * (std::max)(deltaTime, 0.0f);
	if (distance > 1e-6f) {
		bullet.velocity = toTarget * ((std::max)(speed, 0.0f) / distance); // 見た目（軌跡の向き）のため、目標へ向けておく
	}

	if (distance <= catchRadius + step) {
		// このフレームで届く: 受け止める距離まで進んで、止まる（すでに内側なら、その場で）
		if (distance > catchRadius) {
			bullet.position += toTarget * ((distance - catchRadius) / distance);
		}
		result.caught = true;
	} else {
		bullet.position += toTarget * (step / distance);
	}
	result.end = bullet.position;
	return result;
}

bool BulletPiercesAt(const RicochetParams& params, int bounces) {
	return bounces >= params.pierceAfterBounces;
}

bool PierceMemory::Contains(uint32_t id) const {
	for (int i = 0; i < count_; ++i) {
		if (ids_[static_cast<size_t>(i)] == id) {
			return true;
		}
	}
	return false;
}

void PierceMemory::Add(uint32_t id) {
	if (Contains(id)) {
		return;
	}
	ids_[static_cast<size_t>(next_)] = id;
	next_ = (next_ + 1) % kCapacity;
	count_ = (std::min)(count_ + 1, kCapacity);
}

RicochetStepResult AdvanceRicochetBullet(BulletState& bullet, float deltaTime, const AABB* walls, size_t wallCount, const RicochetParams& params) {
	RicochetStepResult result;
	bullet.lifeRemaining -= deltaTime;
	float remaining = deltaTime; // このフレームのうち、まだ進んでいない時間

	while (result.legCount < RicochetStepResult::kMaxLegs) {
		BulletLeg& leg = result.legs[result.legCount++];
		leg.start = bullet.position;
		leg.bounces = bullet.bounces;

		const float radius = BulletRadiusAt(params, bullet.bounces);
		const Vector3 next = bullet.position + bullet.velocity * remaining;
		const RayHit3D hit = FindNearestWallHit(Segment3D{ bullet.position, next }, walls, wallCount, radius);
		if (!hit.hit) {
			bullet.position = next;
			leg.end = next;
			leg.endType = BulletLegEnd::kFlying;
			break;
		}

		// 壁に当たった位置まで進む
		bullet.position = hit.point;
		leg.end = hit.point;
		leg.wallNormal = hit.normal;
		remaining *= 1.0f - hit.t;

		// 跳ね返れるのは、回数が残っていて、水平な向きの面（壁の側面）に当たったときだけ。
		// めり込んだ状態から始まった場合は、面の向きが分からない（0）ので、止まる
		const bool sideFace = LengthSquared(hit.normal) > 0.5f && std::abs(hit.normal.y) < 0.5f;
		if (bullet.bounces >= params.maxBounces || !sideFace) {
			leg.endType = BulletLegEnd::kWallStopped;
			result.alive = false;
			return result;
		}

		leg.endType = BulletLegEnd::kBounced;
		// 面の向きで反射し、速さを上げる（反射そのものは、速さを変えない）
		const float speed = Length(bullet.velocity);
		bullet.velocity = Reflect(bullet.velocity, hit.normal);
		if (speed > 0.0f) {
			bullet.velocity = bullet.velocity * ((speed + params.speedPerBounce) / speed);
		}
		++bullet.bounces;
		// 壁の面から少し離し、大きくなった半径で、壁にめり込んでいれば押し出す（角に近ければ、隣の壁からも）
		bullet.position = bullet.position + hit.normal * kBounceSeparation;
		PushOutOfWalls(bullet.position, walls, wallCount, BulletRadiusAt(params, bullet.bounces));
		// 跳ね返った時点から、寿命を数え直す（このフレームの残りの時間は、これから進む分なので、先に引いておく）
		bullet.lifeRemaining = params.lifetime - remaining;
	}

	result.alive = bullet.lifeRemaining > 0.0f;
	return result;
}

Vector3 ResolveMuzzlePosition(const Vector3& origin, const Vector3& muzzle, float radius, const AABB* walls, size_t wallCount) {
	const RayHit3D hit = FindNearestWallHit(Segment3D{ origin, muzzle }, walls, wallCount, radius);
	if (!hit.hit) {
		return muzzle;
	}
	// 壁（弾の大きさぶん太らせた面）に当たる手前で止め、わずかに戻す。撃つ側の中心が、すでに壁に触れていても、外へ押し出す
	const Vector3 toMuzzle = muzzle - origin;
	const float length = Length(toMuzzle);
	Vector3 position = hit.point;
	if (length > 0.0f) {
		position = position - toMuzzle * (kBounceSeparation / length);
	}
	PushOutOfWalls(position, walls, wallCount, radius);
	return position;
}

} // namespace Shooter
