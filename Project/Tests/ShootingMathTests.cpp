#include "TestFramework.h"
#include "Source/Application/Game/ShootingMath.h"

#include <cmath>

using namespace Engine;
using namespace Shooter;

namespace {

Vector3 V3(float x, float y, float z) { return Vector3{ x, y, z }; }
AABB Box(float x0, float y0, float z0, float x1, float y1, float z1) { return AABB{ V3(x0, y0, z0), V3(x1, y1, z1) }; }

BulletState Bullet(const Vector3& position, const Vector3& velocity, float life) {
	BulletState b;
	b.position = position;
	b.velocity = velocity;
	b.lifeRemaining = life;
	return b;
}

// 一定のフレーム間隔で、押し続けたときの発射数
int CountShots(float seconds, float deltaTime, float interval, bool held = true) {
	float cooldown = 0.0f;
	int total = 0;
	const int frames = static_cast<int>(seconds / deltaTime + 0.5f);
	for (int i = 0; i < frames; ++i) {
		total += ConsumeShots(cooldown, deltaTime, held, interval);
	}
	return total;
}

} // namespace

// ---- 照準 ----

TEST_CASE(ShootingMath_AimDirectionFromPoint) {
	const Vector3 fallback = V3(0, 0, 1);
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(0, 0, 0), V3(5, 0, 0), fallback), V3(1, 0, 0)));
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(0, 0, 0), V3(0, 0, -3), fallback), V3(0, 0, -1)));
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(1, 0, 1), V3(4, 0, 5), fallback), V3(0.6f, 0, 0.8f))); // 3-4-5
	// 高さの違いは無視する（照準の点が、発射位置より高くても低くても、水平な向きになる）
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(0, 0, 0), V3(5, 9, 0), fallback), V3(1, 0, 0)));
	CHECK(AimDirectionFromPoint(V3(0, 1, 0), V3(5, -4, 0), fallback).y == 0.0f);
	// 近すぎて向きが不安定な場合は、fallback
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(0, 0, 0), V3(0.1f, 0, 0.1f), fallback), fallback));
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(2, 0, 2), V3(2, 7, 2), fallback), fallback)); // 真上
	CHECK(NearlyEqual(AimDirectionFromPoint(V3(0, 0, 0), V3(0.5f, 0, 0), fallback, 1.0f), fallback)); // しきい値を指定
}

TEST_CASE(ShootingMath_StickActive) {
	CHECK(!IsStickActive(Vector2{ 0.0f, 0.0f }, 0.3f));
	CHECK(!IsStickActive(Vector2{ 0.2f, 0.0f }, 0.3f));
	CHECK(IsStickActive(Vector2{ 0.0f, -0.5f }, 0.3f));
	CHECK(!IsStickActive(Vector2{ 0.3f, 0.0f }, 0.3f)); // ちょうどしきい値は、傾けていない扱い
	CHECK(IsStickActive(Vector2{ 0.25f, 0.25f }, 0.3f)); // 斜めは、長さで判定
}

TEST_CASE(ShootingMath_ChooseAimSource) {
	CHECK(ChooseAimSource(AimSource::kGamepad, true, false) == AimSource::kMouse);     // マウスが動いた
	CHECK(ChooseAimSource(AimSource::kMouse, false, true) == AimSource::kGamepad);     // スティックを傾けた
	CHECK(ChooseAimSource(AimSource::kMouse, false, false) == AimSource::kMouse);      // 何も操作なし: そのまま
	CHECK(ChooseAimSource(AimSource::kGamepad, false, false) == AimSource::kGamepad);
	CHECK(ChooseAimSource(AimSource::kMouse, true, true) == AimSource::kMouse);        // 同時: そのまま
	CHECK(ChooseAimSource(AimSource::kGamepad, true, true) == AimSource::kGamepad);
}

// ---- 連射 ----

TEST_CASE(ShootingMath_FirstShotIsImmediate) {
	float cooldown = 0.0f;
	CHECK(ConsumeShots(cooldown, 1.0f / 60.0f, true, 0.1f) == 1); // 押した最初のフレームで、すぐ撃てる
	CHECK(ConsumeShots(cooldown, 1.0f / 60.0f, true, 0.1f) == 0); // 次のフレームは、まだ
}

TEST_CASE(ShootingMath_NotHeldDoesNotFire) {
	float cooldown = 0.0f;
	CHECK(ConsumeShots(cooldown, 0.016f, false, 0.1f) == 0);
	CHECK(cooldown == 0.0f);
	CHECK(CountShots(5.0f, 1.0f / 60.0f, 0.1f, false) == 0);
}

TEST_CASE(ShootingMath_FireRateIsFrameRateIndependent) {
	// 10秒間・間隔0.1秒 → 約100発。フレームレートが違っても、ほぼ同じ（最初の1発ぶんの誤差のみ）
	for (float dt : { 1.0f / 144.0f, 1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 15.0f }) {
		int shots = CountShots(10.0f, dt, 0.1f);
		CHECK(shots >= 99 && shots <= 101);
	}
	// 間隔がフレームより短い（1フレームに複数発）場合も、平均は保たれる
	int fast = CountShots(10.0f, 1.0f / 15.0f, 0.03f);
	CHECK(fast >= 330 && fast <= 335);
}

TEST_CASE(ShootingMath_BurstIsCapped) {
	float cooldown = 0.0f;
	CHECK(ConsumeShots(cooldown, 5.0f, true, 0.1f) == 4);       // 長い処理落ちのあとも、一度に大量には出ない
	CHECK(ConsumeShots(cooldown, 0.016f, true, 0.1f) <= 1);     // 持ち越しもしない
	float cooldown2 = 0.0f;
	CHECK(ConsumeShots(cooldown2, 5.0f, true, 0.1f, 2) == 2);   // 上限は指定できる
}

TEST_CASE(ShootingMath_ReleaseAndPressAgain) {
	float cooldown = 0.0f;
	CHECK(ConsumeShots(cooldown, 0.016f, true, 0.5f) == 1);
	CHECK(ConsumeShots(cooldown, 0.016f, false, 0.5f) == 0);   // 離す: 待ち時間は、時間とともに減る
	for (int i = 0; i < 40; ++i) (void)ConsumeShots(cooldown, 0.016f, false, 0.5f); // しばらく離しておく
	CHECK(cooldown == 0.0f);
	CHECK(ConsumeShots(cooldown, 0.016f, true, 0.5f) == 1);    // 押した瞬間に、すぐ出る
	// 連打（すぐ離してすぐ押す）で、間隔を無視して連射できてしまわない
	float tapping = 0.0f;
	int shots = 0;
	for (int i = 0; i < 20; ++i) {
		shots += ConsumeShots(tapping, 0.016f, (i % 2) == 0, 0.5f); // 1フレームおきに押す・離す（約0.3秒）
	}
	CHECK(shots == 1);
}

// ---- 弾 ----

TEST_CASE(ShootingMath_BulletFliesStraight) {
	BulletState bullet = Bullet(V3(0, 1, 0), V3(10, 0, 0), 2.0f);
	BulletStepResult r = AdvanceBullet(bullet, 0.5f, nullptr, 0, 0.15f);
	CHECK(r.alive);
	CHECK(!r.hitWall);
	CHECK(NearlyEqual(bullet.position, V3(5, 1, 0)));
	CHECK_NEAR(bullet.lifeRemaining, 1.5, 1e-6);
}

TEST_CASE(ShootingMath_BulletExpires) {
	BulletState bullet = Bullet(V3(0, 1, 0), V3(1, 0, 0), 0.3f);
	CHECK(AdvanceBullet(bullet, 0.2f, nullptr, 0, 0.15f).alive);
	CHECK(!AdvanceBullet(bullet, 0.2f, nullptr, 0, 0.15f).alive); // 寿命が尽きた
}

TEST_CASE(ShootingMath_BulletStopsAtWallFace) {
	const AABB wall = Box(10, 0, -5, 12, 3, 5);
	BulletState bullet = Bullet(V3(0, 1, 0), V3(20, 0, 0), 5.0f);
	// 1フレームで 1m ずつ進む弾が、壁の手前（弾の半径ぶん）で止まる
	BulletStepResult r;
	for (int i = 0; i < 100 && bullet.position.x < 9.0f; ++i) {
		r = AdvanceBullet(bullet, 0.05f, &wall, 1, 0.15f);
	}
	r = AdvanceBullet(bullet, 0.05f, &wall, 1, 0.15f);
	CHECK(r.hitWall);
	CHECK(!r.alive);
	CHECK_NEAR(r.hitPoint.x, 9.85, 1e-4);          // 壁の面(10) - 半径(0.15)
	CHECK(NearlyEqual(r.hitNormal, V3(-1, 0, 0))); // 手前の面
	CHECK_NEAR(bullet.position.x, 9.85, 1e-4);
}

TEST_CASE(ShootingMath_FastBulletDoesNotTunnelThroughWall) {
	// 1フレームで、薄い壁（厚さ0.2）を飛び越える速さでも、当たる
	const AABB thinWall = Box(5.0f, 0, -5, 5.2f, 3, 5);
	BulletState bullet = Bullet(V3(0, 1, 0), V3(600, 0, 0), 5.0f);
	BulletStepResult r = AdvanceBullet(bullet, 0.1f, &thinWall, 1, 0.1f); // 1フレームで 60m 進む
	CHECK(r.hitWall);
	CHECK_NEAR(r.hitPoint.x, 4.9, 1e-4);
	// 斜めに飛ぶ弾も、同じ
	BulletState diagonal = Bullet(V3(0, 1, -2), V3(300, 0, 100), 5.0f);
	CHECK(AdvanceBullet(diagonal, 0.1f, &thinWall, 1, 0.1f).hitWall);
}

TEST_CASE(ShootingMath_BulletPicksNearestWall) {
	const AABB walls[2] = { Box(20, 0, -5, 22, 3, 5), Box(10, 0, -5, 12, 3, 5) }; // 遠い壁が、先に並んでいる
	BulletState bullet = Bullet(V3(0, 1, 0), V3(500, 0, 0), 5.0f);
	BulletStepResult r = AdvanceBullet(bullet, 0.1f, walls, 2, 0.15f);
	CHECK(r.hitWall);
	CHECK_NEAR(r.hitPoint.x, 9.85, 1e-4);
}

TEST_CASE(ShootingMath_BulletMissesWall) {
	const AABB wall = Box(10, 0, -5, 12, 3, 5);
	// 壁の脇を通る
	BulletState beside = Bullet(V3(0, 1, 8), V3(100, 0, 0), 5.0f);
	CHECK(!AdvanceBullet(beside, 0.5f, &wall, 1, 0.15f).hitWall);
	// 壁から遠ざかる
	BulletState away = Bullet(V3(5, 1, 0), V3(-100, 0, 0), 5.0f);
	CHECK(!AdvanceBullet(away, 0.5f, &wall, 1, 0.15f).hitWall);
	// 壁の上を越える（壁の高さより上）
	BulletState over = Bullet(V3(0, 4.0f, 0), V3(100, 0, 0), 5.0f);
	CHECK(!AdvanceBullet(over, 0.5f, &wall, 1, 0.15f).hitWall);
	// 弾の半径ぶん、壁の脇をかすめると当たる（中心は壁の外側 0.1）
	BulletState grazing = Bullet(V3(0, 1, 5.1f), V3(100, 0, 0), 5.0f);
	CHECK(AdvanceBullet(grazing, 0.5f, &wall, 1, 0.15f).hitWall);
}

// ---- 跳弾 ----

namespace {

// 跳弾の決まり（テスト用: 半径 0.15 → 0.25 → 0.35、威力 1 → 2 → 3）
RicochetParams Ricochet(int maxBounces, float lifetime = 1.5f) {
	RicochetParams params;
	params.maxBounces = maxBounces;
	params.lifetime = lifetime;
	params.baseRadius = 0.15f;
	params.radiusPerBounce = 0.1f;
	params.baseDamage = 1;
	params.damagePerBounce = 1;
	return params;
}

// 跳ね返りを数えながら、弾が消えるまで（または、最大の回数まで）進める
struct RicochetRun {
	int bouncedEvents = 0;
	int stoppedEvents = 0;
	BulletLeg lastLeg;
	bool alive = true;
};

RicochetRun RunUntilGone(BulletState& bullet, const AABB* walls, size_t wallCount, const RicochetParams& params, float deltaTime, int maxFrames) {
	RicochetRun run;
	for (int frame = 0; frame < maxFrames && run.alive; ++frame) {
		const RicochetStepResult step = AdvanceRicochetBullet(bullet, deltaTime, walls, wallCount, params);
		for (int i = 0; i < step.legCount; ++i) {
			run.bouncedEvents += step.legs[i].endType == BulletLegEnd::kBounced ? 1 : 0;
			run.stoppedEvents += step.legs[i].endType == BulletLegEnd::kWallStopped ? 1 : 0;
			run.lastLeg = step.legs[i];
		}
		run.alive = step.alive;
	}
	return run;
}

} // namespace

TEST_CASE(Ricochet_StagesGrowWithBounces) {
	const RicochetParams params = Ricochet(2);
	CHECK_NEAR(BulletRadiusAt(params, 0), 0.15, 1e-6);
	CHECK_NEAR(BulletRadiusAt(params, 1), 0.25, 1e-6);
	CHECK_NEAR(BulletRadiusAt(params, 2), 0.35, 1e-6);
	CHECK(BulletDamageAt(params, 0) == 1);
	CHECK(BulletDamageAt(params, 1) == 2);
	CHECK(BulletDamageAt(params, 2) == 3);
	// 負の回数は、跳ね返る前と同じ
	CHECK_NEAR(BulletRadiusAt(params, -1), 0.15, 1e-6);
	CHECK(BulletDamageAt(params, -3) == 1);
}

TEST_CASE(Ricochet_BouncesOffWallAndKeepsMovingInSameFrame) {
	const AABB wall = Box(10, 0, -5, 12, 3, 5);
	// 1フレームで 20m 進む。壁の手前 9.85 で跳ね返り、残りの時間で、戻る向きに進み続ける
	BulletState bullet = Bullet(V3(0, 1, 0), V3(20, 0, 0), 0.6f); // 寿命 0.6 は、このフレーム(1秒)で尽きるが、跳ね返りで戻る
	const RicochetStepResult step = AdvanceRicochetBullet(bullet, 1.0f, &wall, 1, Ricochet(2));
	CHECK(step.alive);
	CHECK(step.legCount == 2);
	// 1つ目の区間: 壁まで。跳ね返る前の段階
	CHECK(step.legs[0].endType == BulletLegEnd::kBounced);
	CHECK(step.legs[0].bounces == 0);
	CHECK_NEAR(step.legs[0].end.x, 9.85, 1e-4);
	CHECK(NearlyEqual(step.legs[0].wallNormal, V3(-1, 0, 0)));
	// 2つ目の区間: 跳ね返ったあと。大きくなった半径(0.25)ぶん、壁から離れて始まる
	CHECK(step.legs[1].endType == BulletLegEnd::kFlying);
	CHECK(step.legs[1].bounces == 1);
	CHECK(step.legs[1].start.x < 9.75f && step.legs[1].start.x > 9.74f);
	// 弾の状態: 向きが反転し、残りの時間(1 - 9.85/20 = 0.5075秒)ぶん進んでいる
	CHECK(bullet.bounces == 1);
	CHECK(NearlyEqual(bullet.velocity, V3(-20, 0, 0)));
	CHECK_NEAR(bullet.position.x, 9.749 - 20.0 * 0.5075, 1e-3);
	CHECK_NEAR(bullet.position.y, 1.0, 1e-6); // 高さは変わらない
	// 寿命は、跳ね返った時点から数え直している
	CHECK_NEAR(bullet.lifeRemaining, 1.5 - 0.5075, 1e-4);
}

TEST_CASE(Ricochet_ReflectsAtAnAngle) {
	const AABB wall = Box(-20, 0, 10, 20, 3, 12); // 奥の壁（面は z = 10）
	BulletState bullet = Bullet(V3(0, 1, 0), V3(3, 0, 4), 10.0f);
	RicochetStepResult step = AdvanceRicochetBullet(bullet, 3.0f, &wall, 1, Ricochet(2));
	CHECK(step.legCount == 2);
	CHECK(step.legs[0].endType == BulletLegEnd::kBounced);
	CHECK(NearlyEqual(bullet.velocity, V3(3, 0, -4))); // 面に垂直な成分だけが反転する（入射角 = 反射角）
}

TEST_CASE(Ricochet_StopsAfterUsingUpBounces) {
	// 左右の壁の間を、往復する
	const AABB walls[2] = { Box(10, 0, -5, 12, 3, 5), Box(-12, 0, -5, -10, 3, 5) };
	for (int maxBounces = 0; maxBounces <= 3; ++maxBounces) {
		BulletState bullet = Bullet(V3(0, 1, 0), V3(20, 0, 0), 100.0f);
		const RicochetRun run = RunUntilGone(bullet, walls, 2, Ricochet(maxBounces), 0.05f, 1000);
		CHECK(!run.alive);
		CHECK(run.bouncedEvents == maxBounces); // ちょうど決めた回数だけ跳ね返り
		CHECK(run.stoppedEvents == 1);          // 次に壁へ当たったとき、消える
		CHECK(bullet.bounces == maxBounces);
		CHECK(run.lastLeg.endType == BulletLegEnd::kWallStopped);
		// 最後に当たった面は、その段階の半径ぶん手前（右の壁は 10 - 半径、左の壁は -10 + 半径）
		const double radius = 0.15 + 0.1 * maxBounces;
		const double expected = (maxBounces % 2 == 0) ? 10.0 - radius : -10.0 + radius;
		CHECK_NEAR(run.lastLeg.end.x, expected, 1e-3);
	}
}

TEST_CASE(Ricochet_ZeroBouncesMatchesPlainBullet) {
	// 跳ね返りなしの決まりは、跳ね返らない弾と同じ位置で止まる
	const AABB wall = Box(10, 0, -5, 12, 3, 5);
	BulletState plain = Bullet(V3(0, 1, 0), V3(500, 0, 0), 5.0f);
	BulletState ricochet = plain;
	const BulletStepResult a = AdvanceBullet(plain, 0.1f, &wall, 1, 0.15f);
	const RicochetStepResult b = AdvanceRicochetBullet(ricochet, 0.1f, &wall, 1, Ricochet(0));
	CHECK(a.hitWall && !a.alive);
	CHECK(!b.alive);
	CHECK(b.legCount == 1);
	CHECK(b.legs[0].endType == BulletLegEnd::kWallStopped);
	CHECK(NearlyEqual(b.legs[0].end, a.hitPoint));
	CHECK(NearlyEqual(ricochet.position, plain.position));
}

TEST_CASE(Ricochet_CornerBouncesTwiceInOneFrame) {
	// 右の壁と奥の壁の角へ、まっすぐ斜めに撃つ。1フレームのうちに、両方の壁で跳ね返って、来た向きへ戻る
	const AABB walls[2] = { Box(10, 0, -20, 12, 3, 20), Box(-20, 0, 10, 20, 3, 12) };
	BulletState bullet = Bullet(V3(0, 1, 0), V3(10, 0, 10), 10.0f);
	const RicochetStepResult step = AdvanceRicochetBullet(bullet, 2.0f, walls, 2, Ricochet(2));
	CHECK(step.alive);
	CHECK(bullet.bounces == 2);
	CHECK(NearlyEqual(bullet.velocity, V3(-10, 0, -10)));
	CHECK(step.legs[step.legCount - 1].endType == BulletLegEnd::kFlying);
	// 角に引っかからず、壁から離れた場所まで戻っている
	CHECK(bullet.position.x < 0.0f && bullet.position.z < 0.0f);
}

TEST_CASE(Ricochet_StaysOutOfWalls) {
	// 跳ね返りを繰り返しても、弾の中心は、その段階の半径ぶん太らせた壁の内側に入らない
	const AABB walls[4] = { Box(10, 0, -12, 12, 3, 12), Box(-12, 0, -12, -10, 3, 12), Box(-12, 0, 10, 12, 3, 12), Box(-12, 0, -12, 12, 3, -10) };
	const RicochetParams params = Ricochet(5, 100.0f);
	BulletState bullet = Bullet(V3(1, 1, 2), V3(17, 0, 29), 100.0f);
	bool alwaysOutside = true;
	for (int frame = 0; frame < 600; ++frame) {
		const RicochetStepResult step = AdvanceRicochetBullet(bullet, 1.0f / 60.0f, walls, 4, params);
		if (!step.alive) {
			break;
		}
		const float r = BulletRadiusAt(params, bullet.bounces);
		const bool inside = std::abs(bullet.position.x) > 10.0f - r + 1e-4f || std::abs(bullet.position.z) > 10.0f - r + 1e-4f;
		alwaysOutside = alwaysOutside && !inside;
	}
	CHECK(alwaysOutside);
	CHECK(bullet.bounces == 5); // 最後まで跳ね返った
}

TEST_CASE(Ricochet_DoesNotBounceOffTopOrWhenEmbedded) {
	const AABB box = Box(-5, 0, -5, 5, 3, 5);
	// 上から落ちてきて、上面に当たった場合は、跳ね返らない
	BulletState falling = Bullet(V3(0, 5, 0), V3(0, -10, 0), 5.0f);
	RicochetStepResult step = AdvanceRicochetBullet(falling, 1.0f, &box, 1, Ricochet(2));
	CHECK(!step.alive);
	CHECK(step.legs[0].endType == BulletLegEnd::kWallStopped);
	CHECK(falling.bounces == 0);
	// 最初から壁にめり込んでいる（面の向きが分からない）場合も、跳ね返らずに消える
	BulletState embedded = Bullet(V3(0, 1, 0), V3(10, 0, 0), 5.0f);
	step = AdvanceRicochetBullet(embedded, 0.1f, &box, 1, Ricochet(2));
	CHECK(!step.alive);
	CHECK(step.legs[0].endType == BulletLegEnd::kWallStopped);
	CHECK(embedded.bounces == 0);
}

TEST_CASE(Ricochet_ExpiresWithoutWalls) {
	BulletState bullet = Bullet(V3(0, 1, 0), V3(10, 0, 0), 0.3f);
	CHECK(AdvanceRicochetBullet(bullet, 0.2f, nullptr, 0, Ricochet(2)).alive);
	const RicochetStepResult step = AdvanceRicochetBullet(bullet, 0.2f, nullptr, 0, Ricochet(2));
	CHECK(!step.alive); // 寿命が尽きた
	CHECK(step.legCount == 1);
	CHECK(step.legs[0].endType == BulletLegEnd::kFlying);
}

// ---- 貫通 ----

TEST_CASE(Ricochet_PiercesAfterBounces) {
	RicochetParams params;
	params.maxBounces = 4;
	params.pierceAfterBounces = 1;
	CHECK(!BulletPiercesAt(params, 0)); // 撃ったばかりの弾は、最初の敵で消える
	CHECK(BulletPiercesAt(params, 1));  // 1回でも跳ね返ったら、貫通する
	CHECK(BulletPiercesAt(params, 4));
	params.pierceAfterBounces = 0;
	CHECK(BulletPiercesAt(params, 0));  // 0 なら、最初から貫通
	params.pierceAfterBounces = 5;
	for (int bounces = 0; bounces <= params.maxBounces; ++bounces) {
		CHECK(!BulletPiercesAt(params, bounces)); // 跳ね返れる回数より大きければ、貫通しない
	}
}

TEST_CASE(PierceMemory_RemembersAndClears) {
	PierceMemory memory;
	CHECK(memory.GetCount() == 0);
	CHECK(!memory.Contains(7));
	memory.Add(7);
	memory.Add(9);
	memory.Add(7); // 同じ敵は、1度だけ
	CHECK(memory.GetCount() == 2);
	CHECK(memory.Contains(7));
	CHECK(memory.Contains(9));
	CHECK(!memory.Contains(8));
	memory.Clear(); // 跳ね返ったら、忘れる
	CHECK(memory.GetCount() == 0);
	CHECK(!memory.Contains(7));
}

TEST_CASE(PierceMemory_ForgetsOldestWhenFull) {
	PierceMemory memory;
	for (uint32_t id = 1; id <= static_cast<uint32_t>(PierceMemory::kCapacity); ++id) {
		memory.Add(id);
	}
	CHECK(memory.GetCount() == PierceMemory::kCapacity);
	CHECK(memory.Contains(1));
	memory.Add(1000); // 満杯: 最も古い（1）を忘れる
	CHECK(memory.GetCount() == PierceMemory::kCapacity);
	CHECK(!memory.Contains(1));
	CHECK(memory.Contains(2));
	CHECK(memory.Contains(1000));
}

// ---- 跳ね返るほど速くなる ----

TEST_CASE(Ricochet_SpeedsUpOnEachBounce) {
	// 左右の壁の間を往復する。跳ね返るたびに、速さが 5 ずつ増える
	const AABB walls[2] = { Box(10, 0, -5, 12, 3, 5), Box(-12, 0, -5, -10, 3, 5) };
	RicochetParams params = Ricochet(4, 100.0f);
	params.speedPerBounce = 5.0f;
	BulletState bullet = Bullet(V3(0, 1, 0), V3(20, 0, 0), 100.0f);
	int lastBounces = 0;
	for (int frame = 0; frame < 2000; ++frame) {
		const RicochetStepResult step = AdvanceRicochetBullet(bullet, 1.0f / 120.0f, walls, 2, params);
		if (!step.alive) {
			break;
		}
		if (bullet.bounces != lastBounces) {
			lastBounces = bullet.bounces;
			CHECK_NEAR(Length(bullet.velocity), 20.0 + 5.0 * bullet.bounces, 1e-3);
			CHECK(std::abs(bullet.velocity.z) < 1e-5f); // 向きは、反射のまま（速さだけが増える）
		}
	}
	CHECK(lastBounces == 4);
}

TEST_CASE(Ricochet_RestOfFrameUsesNewSpeed) {
	// 跳ね返ったあとの残りの時間（1 - 9.85/20 = 0.5075秒）は、増えた速さ（20 + 10 = 30）で進む
	const AABB wall = Box(10, 0, -5, 12, 3, 5);
	RicochetParams params = Ricochet(2);
	params.speedPerBounce = 10.0f;
	BulletState bullet = Bullet(V3(0, 1, 0), V3(20, 0, 0), 5.0f);
	AdvanceRicochetBullet(bullet, 1.0f, &wall, 1, params);
	CHECK(NearlyEqual(bullet.velocity, V3(-30, 0, 0)));
	CHECK_NEAR(bullet.position.x, 9.749 - 30.0 * 0.5075, 1e-3);
}

TEST_CASE(Ricochet_NoSpeedUpByDefault) {
	const AABB wall = Box(10, 0, -5, 12, 3, 5);
	BulletState bullet = Bullet(V3(0, 1, 0), V3(20, 0, 0), 5.0f);
	AdvanceRicochetBullet(bullet, 1.0f, &wall, 1, RicochetParams{});
	CHECK_NEAR(Length(bullet.velocity), 20.0, 1e-4); // speedPerBounce が 0 なら、速さは変わらない
}

// ---- 呼び戻し ----

TEST_CASE(Recall_MovesStraightTowardTarget) {
	BulletState bullet = Bullet(V3(10, 1, 0), V3(0, 0, 26), 1.0f);
	const RecallStepResult r = AdvanceRecalledBullet(bullet, 0.1f, V3(0, 1, 0), 30.0f, 1.0f);
	CHECK(!r.caught);
	CHECK(NearlyEqual(r.start, V3(10, 1, 0)));
	CHECK(NearlyEqual(bullet.position, V3(7, 1, 0)));       // 30 × 0.1 = 3 だけ、目標へ
	CHECK(NearlyEqual(r.end, bullet.position));
	CHECK(NearlyEqual(bullet.velocity, V3(-30, 0, 0)));      // 向きも、目標へ向き直す（軌跡の向きのため）
}

TEST_CASE(Recall_CatchesWithinRadius) {
	// このフレームで、受け止める距離まで届く: その位置で止まる
	BulletState bullet = Bullet(V3(3, 1, 0), V3(0, 0, 0), 1.0f);
	RecallStepResult r = AdvanceRecalledBullet(bullet, 0.1f, V3(0, 1, 0), 30.0f, 1.0f);
	CHECK(r.caught);
	CHECK(NearlyEqual(bullet.position, V3(1, 1, 0)));
	// すでに内側にいれば、その場で受け止める
	BulletState inside = Bullet(V3(0.5f, 1, 0), V3(0, 0, 0), 1.0f);
	r = AdvanceRecalledBullet(inside, 0.016f, V3(0, 1, 0), 30.0f, 1.0f);
	CHECK(r.caught);
	CHECK(NearlyEqual(inside.position, V3(0.5f, 1, 0)));
	// 目標と同じ位置でも、壊れない
	BulletState same = Bullet(V3(0, 1, 0), V3(5, 0, 0), 1.0f);
	CHECK(AdvanceRecalledBullet(same, 0.016f, V3(0, 1, 0), 30.0f, 1.0f).caught);
}

TEST_CASE(Recall_FollowsMovingTargetAndAlwaysArrives) {
	// 目標（自機）が動き回っても、毎フレーム向き直して、必ず届く（自機より速く戻るので）
	BulletState bullet = Bullet(V3(-18, 1, 12), V3(0, 0, 0), 1.0f);
	Vector3 target = V3(15, 1, -10);
	bool caught = false;
	int frames = 0;
	for (; frames < 600 && !caught; ++frames) {
		const float t = static_cast<float>(frames) / 60.0f;
		target = V3(15.0f + 7.0f * std::sin(t * 3.0f) * 0.3f, 1.0f, -10.0f + 7.0f * t * 0.2f); // ゆっくり動く
		caught = AdvanceRecalledBullet(bullet, 1.0f / 60.0f, target, 36.0f, 1.0f).caught;
	}
	CHECK(caught);
	CHECK(frames < 120); // 2秒以内に戻る（およそ 40 の距離を、36 の速さで）
}

TEST_CASE(Recall_IgnoresWalls) {
	// 壁は通り抜ける（呼び戻しの計算には、壁を渡さない）: 目標の手前に壁があっても、まっすぐ進む
	BulletState bullet = Bullet(V3(10, 1, 0), V3(0, 0, 0), 1.0f);
	const RecallStepResult r = AdvanceRecalledBullet(bullet, 0.5f, V3(-10, 1, 0), 30.0f, 1.0f);
	CHECK(!r.caught);
	CHECK_NEAR(bullet.position.x, -5.0, 1e-4); // x = 0 の壁があっても、関係なく 15 進む
}

// ---- 照準の点線 ----

TEST_CASE(DottedLine_EvenlySpacedAndStopsBeforeEnd) {
	Vector3 points[16];
	const int count = LayoutDottedLine(V3(0, 1, 0), V3(1, 1, 0), 0.3f, 0.0f, points, 16);
	CHECK(count == 4); // 0, 0.3, 0.6, 0.9（1.0 の手前で止める）
	for (int i = 0; i < count; ++i) {
		CHECK(NearlyEqual(points[i], V3(0.3f * static_cast<float>(i), 1, 0)));
	}
}

TEST_CASE(DottedLine_PhaseShiftsPointsTowardEnd) {
	// phase を増やすと、点が to の方へずれる（時間で増やすと、流れて見える）
	Vector3 a[16];
	Vector3 b[16];
	LayoutDottedLine(V3(0, 0, 0), V3(0, 0, 2), 0.5f, 0.0f, a, 16);
	LayoutDottedLine(V3(0, 0, 0), V3(0, 0, 2), 0.5f, 0.1f, b, 16);
	CHECK_NEAR(b[0].z - a[0].z, 0.1, 1e-5);
	// spacing を超える phase・負の phase は、余りを使う（一周したら、同じ並び）
	Vector3 c[16];
	LayoutDottedLine(V3(0, 0, 0), V3(0, 0, 2), 0.5f, 0.6f, c, 16);
	CHECK_NEAR(c[0].z, 0.1, 1e-5);
	LayoutDottedLine(V3(0, 0, 0), V3(0, 0, 2), 0.5f, -0.1f, c, 16);
	CHECK_NEAR(c[0].z, 0.4, 1e-5);
}

TEST_CASE(DottedLine_RespectsLimitsAndBadInput) {
	Vector3 points[3];
	CHECK(LayoutDottedLine(V3(0, 0, 0), V3(10, 0, 0), 0.5f, 0.0f, points, 3) == 3); // 最大数まで
	CHECK(LayoutDottedLine(V3(0, 0, 0), V3(10, 0, 0), 0.0f, 0.0f, points, 3) == 0); // 間隔が0
	CHECK(LayoutDottedLine(V3(1, 0, 1), V3(1, 0, 1), 0.5f, 0.0f, points, 3) == 0);  // 長さが0
	CHECK(LayoutDottedLine(V3(0, 0, 0), V3(10, 0, 0), 0.5f, 0.0f, nullptr, 3) == 0);
}


TEST_CASE(Muzzle_StaysOutsideWallWhenFiringIntoIt) {
	// x = 1 から先が壁。中心 x = 0.5 から、+x へ 0.8 先に撃とうとすると、撃つ位置は壁の中になる
	const AABB walls[] = { AABB{ Vector3{ 1.0f, 0.0f, -5.0f }, Vector3{ 3.0f, 3.0f, 5.0f } } };
	const float radius = 0.15f;
	const Vector3 center = Vector3{ 0.5f, 1.0f, 0.0f };
	const Vector3 muzzle = ResolveMuzzlePosition(center, center + Vector3{ 0.8f, 0.0f, 0.0f }, radius, walls, 1);
	CHECK(muzzle.x <= 1.0f - radius + 1e-4f); // 弾の大きさぶん、壁の手前
	CHECK(muzzle.x > center.x);              // 中心よりは、前
	CHECK_NEAR(muzzle.y, 1.0, 1e-5);
	CHECK_NEAR(muzzle.z, 0.0, 1e-5);

	// そこから飛ばすと、壁の中で止まらず、跳ね返る
	BulletState bullet;
	bullet.position = muzzle;
	bullet.velocity = Vector3{ 10.0f, 0.0f, 0.0f };
	bullet.lifeRemaining = 1.5f;
	const RicochetStepResult step = AdvanceRicochetBullet(bullet, 1.0f / 60.0f, walls, 1, Ricochet(2));
	CHECK(step.alive);
	CHECK(bullet.bounces == 1);
	CHECK(bullet.velocity.x < 0.0f);
}

TEST_CASE(Muzzle_UnchangedWithoutWallInBetween) {
	const AABB walls[] = { AABB{ Vector3{ 5.0f, 0.0f, -5.0f }, Vector3{ 7.0f, 3.0f, 5.0f } } };
	const Vector3 center = Vector3{ 0.0f, 1.0f, 0.0f };
	const Vector3 wanted = center + Vector3{ 0.8f, 0.0f, 0.0f };
	const Vector3 muzzle = ResolveMuzzlePosition(center, wanted, 0.15f, walls, 1);
	CHECK(muzzle.x == wanted.x && muzzle.y == wanted.y && muzzle.z == wanted.z);
}
