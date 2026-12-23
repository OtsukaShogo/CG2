#include "TestFramework.h"
#include "3D/ParticleEffectMath.h"
#include "3D/ParticleTemplates.h"
#include "Math/MathUtil.h"

#include <cmath>
#include <random>
#include <vector>

using namespace Engine;

namespace {

Vector3 V3(float x, float y, float z) { return Vector3{ x, y, z }; }
Vector4 V4(float x, float y, float z, float w) { return Vector4{ x, y, z, w }; }

}

TEST_CASE(ParticleEffect_StepMovesAndAges) {
	Particle p;
	p.velocity = V3(2, 0, 0);
	p.lifetime = 1.0f;
	CHECK(StepParticle(p, 0.5f));
	CHECK_NEAR(p.position.x, 1.0, 1e-5);
	CHECK_NEAR(p.age, 0.5, 1e-6);
	CHECK(StepParticle(p, 0.25f));
	CHECK_NEAR(p.position.x, 1.5, 1e-5);
}

TEST_CASE(ParticleEffect_FieldAcceleratesOnlyInside) {
	AccelerationField field;
	field.acceleration = V3(4, 0, 0);
	field.area = AABB{ V3(-1, -1, -1), V3(1, 1, 1) };

	Particle inside;                  // 範囲内: 加速度 × 時間だけ、速度が変わる
	ApplyField(inside, field, 0.5f);
	CHECK_NEAR(inside.velocity.x, 2.0, 1e-5);

	Particle outside;                 // 範囲外: 変わらない
	outside.position = V3(3, 0, 0);
	ApplyField(outside, field, 0.5f);
	CHECK_NEAR(outside.velocity.x, 0.0, 1e-6);

	Particle edge;                    // 境界上は、範囲内
	edge.position = V3(1, 1, 1);
	ApplyField(edge, field, 1.0f);
	CHECK_NEAR(edge.velocity.x, 4.0, 1e-5);
}

TEST_CASE(ParticleEffect_StepUpdatesRotationColorAndSize) {
	Particle p;
	p.lifetime = 1.0f;
	p.angularVelocity = V3(0, 0, 2);
	p.startColor = V4(1, 0, 0, 1);
	p.endColor = V4(0, 0, 1, 0);
	p.startSize = 1.0f;
	p.endSize = 3.0f;                 // 膨らむ
	CHECK(StepParticle(p, 0.5f));
	CHECK_NEAR(p.rotation.z, 1.0, 1e-5);
	CHECK_NEAR(p.color.x, 0.5, 1e-5); // 今の色・大きさは、半分まで進んだ値
	CHECK_NEAR(p.color.z, 0.5, 1e-5);
	CHECK_NEAR(p.size, 2.0, 1e-5);
}

TEST_CASE(ParticleEffect_FadeInStartsTransparent) {
	Particle p;
	p.lifetime = 1.0f;
	p.startColor = V4(1, 1, 1, 1);
	p.endColor = V4(1, 1, 1, 1);
	p.fadeInRatio = 0.5f;
	CHECK_NEAR(ParticleColor(p).w, 0.0, 1e-6); // 生まれた瞬間は、透明
	p.age = 0.25f;
	CHECK_NEAR(ParticleColor(p).w, 0.5, 1e-5); // フェードインの途中
	p.age = 0.75f;
	CHECK_NEAR(ParticleColor(p).w, 1.0, 1e-5); // フェードインのあとは、そのままの色
}

TEST_CASE(ParticleEffect_RotationSettingsAreApplied) {
	std::mt19937 random(11);
	std::vector<Particle> out;
	EmitSettings settings;
	settings.count = 30;
	settings.rotationJitter = V3(0, 0, 1);
	settings.angularVelocityMin = V3(0, 0, 2);
	settings.angularVelocityMax = V3(0, 0, 3);
	settings.fadeInRatio = 0.3f;
	MakeNewParticles(settings, V3(0, 0, 0), random, out);
	bool ok = true;
	for (const Particle& p : out) {
		ok = ok && p.rotation.x == 0.0f && std::fabs(p.rotation.z) <= 1.0f + 1e-5f &&
			p.angularVelocity.z >= 2.0f - 1e-5f && p.angularVelocity.z <= 3.0f + 1e-5f && p.fadeInRatio == 0.3f;
	}
	CHECK(ok);
}

TEST_CASE(ParticleTemplates_AreValid) {
	const ParticleTemplate templates[] = {
		ParticleTemplates::Fire(), ParticleTemplates::Spark(), ParticleTemplates::Smoke(), ParticleTemplates::Explosion(),
		ParticleTemplates::Sparkle(), ParticleTemplates::Debris(),
	};
	for (const ParticleTemplate& t : templates) {
		CHECK(t.emit.count > 0);
		CHECK(t.emit.lifetimeMin > 0.0f && t.emit.lifetimeMin <= t.emit.lifetimeMax);
		CHECK(t.emit.sizeMin > 0.0f && t.emit.sizeMin <= t.emit.sizeMax);
		CHECK(t.emit.startColor.w > 0.0f);
		CHECK(t.appearance.capacity > 0);
	}
	// 破片は立方体で、カメラの方へは向けない
	const ParticleTemplate debris = ParticleTemplates::Debris();
	CHECK(debris.appearance.primitive.has_value() && *debris.appearance.primitive == PrimitiveType::kBox);
	CHECK(!debris.appearance.useBillboard);
	// 炎は、更新処理で色を決め、終盤に消える
	ParticleTemplate fire = ParticleTemplates::Fire();
	CHECK(static_cast<bool>(fire.updater));
	Particle p;
	p.lifetime = 1.0f;
	p.age = 0.999f;
	fire.updater(p, 0.0f);
	CHECK(p.color.w < 0.01f);
	// 煙は膨らみ、通常ブレンド
	CHECK(ParticleTemplates::Smoke().emit.endSizeRatio > 1.0f);
	CHECK(ParticleTemplates::Smoke().appearance.blendMode == BlendMode::kNormal);
	CHECK(ParticleTemplates::Smoke().appearance.textureFilePath == "Resource/smoke.png"); // アルファを持つテクスチャ
}

TEST_CASE(ParticleEffect_StepDiesAtLifetime) {
	Particle p;
	p.lifetime = 0.3f;
	CHECK(StepParticle(p, 0.2f));
	CHECK(!StepParticle(p, 0.2f));  // 寿命を超えたら、消してよい
	Particle exact;
	exact.lifetime = 0.5f;
	CHECK(!StepParticle(exact, 0.5f)); // ちょうどでも、消す
}

TEST_CASE(ParticleEffect_AccelerationAppliesGravity) {
	Particle p;
	p.acceleration = V3(0, -10, 0);
	p.lifetime = 5.0f;
	for (int i = 0; i < 60; ++i) (void)StepParticle(p, 1.0f / 60.0f);
	CHECK_NEAR(p.velocity.y, -10.0, 1e-3); // 1秒で、速度が -10
	CHECK(p.position.y < 0.0f);
}

TEST_CASE(ParticleEffect_DragIsFrameRateIndependent) {
	// 1秒後の速度が、フレームレートによらず、ほぼ同じ（e^-drag 倍）
	for (float dt : { 1.0f / 30.0f, 1.0f / 60.0f, 1.0f / 144.0f }) {
		Particle p;
		p.velocity = V3(10, 0, 0);
		p.drag = 2.0f;
		p.lifetime = 10.0f;
		const int frames = static_cast<int>(1.0f / dt + 0.5f);
		for (int i = 0; i < frames; ++i) (void)StepParticle(p, dt);
		CHECK_NEAR(p.velocity.x, 10.0 * std::exp(-2.0), 0.05);
	}
}

TEST_CASE(ParticleEffect_ColorAndSizeInterpolate) {
	Particle p;
	p.startColor = V4(1, 0, 0, 1);
	p.endColor = V4(0, 0, 1, 0);
	p.startSize = 1.0f;
	p.endSize = 0.0f;
	p.lifetime = 1.0f;
	CHECK(NearlyEqual(ParticleColor(p).x, 1.0f));
	CHECK_NEAR(ParticleSize(p), 1.0, 1e-6);
	p.age = 0.5f;
	CHECK_NEAR(ParticleColor(p).x, 0.5, 1e-6);
	CHECK_NEAR(ParticleColor(p).z, 0.5, 1e-6);
	CHECK_NEAR(ParticleColor(p).w, 0.5, 1e-6); // 透明度も補間する
	CHECK_NEAR(ParticleSize(p), 0.5, 1e-6);
	p.age = 5.0f;                               // 寿命を超えても、終了の値のまま
	CHECK_NEAR(ParticleProgress(p), 1.0, 1e-9);
	CHECK_NEAR(ParticleSize(p), 0.0, 1e-6);
	Particle zero;
	zero.lifetime = 0.0f;                       // 寿命0: 0除算にならない
	CHECK_NEAR(ParticleProgress(zero), 1.0, 1e-9);
}

TEST_CASE(ParticleEffect_RandomDirectionIsUnitAndInsideCone) {
	std::mt19937 random(1);
	const Vector3 axis = Normalize(V3(1, 2, -0.5f));
	const float spread = ToRadians(30.0f);
	int outside = 0, notUnit = 0;
	float maxAngle = 0.0f;
	for (int i = 0; i < 3000; ++i) {
		const Vector3 d = RandomDirectionInCone(random, axis, spread);
		notUnit += std::abs(Length(d) - 1.0f) > 1e-4f;
		const float angle = std::acos((std::clamp)(Dot(d, axis), -1.0f, 1.0f));
		maxAngle = (std::max)(maxAngle, angle);
		outside += angle > spread + 1e-3f;
	}
	CHECK(notUnit == 0);
	CHECK(outside == 0);
	CHECK(maxAngle > spread * 0.9f); // 円錐の縁の近くまで、実際に広がる
}

TEST_CASE(ParticleEffect_RandomDirectionFullSphereCoversAllSides) {
	std::mt19937 random(2);
	int up = 0, down = 0, left = 0, right = 0;
	for (int i = 0; i < 4000; ++i) {
		const Vector3 d = RandomDirectionInCone(random, V3(0, 1, 0), kPi);
		up += d.y > 0.5f; down += d.y < -0.5f; left += d.x < -0.5f; right += d.x > 0.5f;
	}
	CHECK(up > 400 && down > 400 && left > 400 && right > 400); // 全方向に出る
	// 向きの指定がなければ、全方向
	int upward = 0;
	for (int i = 0; i < 2000; ++i) upward += RandomDirectionInCone(random, V3(0, 0, 0), 1.0f).y > 0.0f;
	CHECK(upward > 800 && upward < 1200);
}

TEST_CASE(ParticleEffect_RandomDirectionZeroSpreadIsStraight) {
	std::mt19937 random(3);
	const Vector3 axis = Normalize(V3(0, 0, 1));
	bool straight = true;
	for (int i = 0; i < 100; ++i) {
		straight = straight && NearlyEqual(RandomDirectionInCone(random, axis, 0.0f), axis, 1e-3f);
	}
	CHECK(straight);
}

TEST_CASE(ParticleEffect_MakeNewParticlesFollowsSettings) {
	std::mt19937 random(4);
	EmitSettings burst;
	burst.count = 50;
	burst.speedMin = 3.0f;
	burst.speedMax = 5.0f;
	burst.lifetimeMin = 0.2f;
	burst.lifetimeMax = 0.4f;
	burst.sizeMin = 0.1f;
	burst.sizeMax = 0.3f;
	burst.endSizeRatio = 0.5f;
	burst.direction = V3(0, 0, 1);
	burst.spreadAngle = ToRadians(20.0f);
	burst.positionJitter = V3(0.1f, 0.0f, 0.1f);
	burst.acceleration = V3(0, -9, 0);
	burst.drag = 1.5f;

	std::vector<Particle> out;
	MakeNewParticles(burst, V3(10, 1, 5), random, out);
	CHECK(out.size() == 50);

	int bad = 0;
	for (const Particle& p : out) {
		const float speed = Length(p.velocity);
		bad += speed < 3.0f - 1e-3f || speed > 5.0f + 1e-3f;
		bad += p.lifetime < 0.2f - 1e-5f || p.lifetime > 0.4f + 1e-5f;
		bad += p.startSize < 0.1f - 1e-5f || p.startSize > 0.3f + 1e-5f;
		bad += std::abs(p.endSize - p.startSize * 0.5f) > 1e-5f;
		bad += std::abs(p.position.x - 10.0f) > 0.1f + 1e-5f || p.position.y != 1.0f || std::abs(p.position.z - 5.0f) > 0.1f + 1e-5f;
		bad += !(p.acceleration == V3(0, -9, 0)) || p.drag != 1.5f || p.age != 0.0f;
		bad += Dot(Normalize(p.velocity), V3(0, 0, 1)) < std::cos(ToRadians(20.0f)) - 1e-3f; // 円錐の内側
	}
	CHECK(bad == 0);

	// 追加は、末尾へ（すでにあるものを壊さない）
	MakeNewParticles(burst, V3(0, 0, 0), random, out);
	CHECK(out.size() == 100);
}

TEST_CASE(ParticleEffect_MakeNewParticlesIsReproducible) {
	EmitSettings burst;
	burst.count = 5;
	std::vector<Particle> a, b;
	std::mt19937 r1(77), r2(77);
	MakeNewParticles(burst, V3(0, 0, 0), r1, a);
	MakeNewParticles(burst, V3(0, 0, 0), r2, b);
	bool same = a.size() == b.size();
	for (size_t i = 0; same && i < a.size(); ++i) same = a[i].velocity == b[i].velocity && a[i].lifetime == b[i].lifetime;
	CHECK(same); // 同じ種なら、同じ結果
}

TEST_CASE(ParticleEffect_MakeNewParticlesZeroCountAndReversedRanges) {
	std::mt19937 random(5);
	std::vector<Particle> out;
	EmitSettings none;
	none.count = 0;
	MakeNewParticles(none, V3(0, 0, 0), random, out);
	CHECK(out.empty());

	EmitSettings reversed;           // min > max でも、範囲内に収まり、寿命が0にならない
	reversed.count = 20;
	reversed.speedMin = 5.0f;
	reversed.speedMax = 2.0f;
	reversed.lifetimeMin = 0.0f;
	reversed.lifetimeMax = 0.0f;
	MakeNewParticles(reversed, V3(0, 0, 0), random, out);
	bool ok = true;
	for (const Particle& p : out) {
		ok = ok && Length(p.velocity) >= 2.0f - 1e-3f && Length(p.velocity) <= 5.0f + 1e-3f && p.lifetime > 0.0f;
	}
	CHECK(ok);
}
