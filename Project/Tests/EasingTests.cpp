#include "TestFramework.h"
#include "Math/Easing.h"

using namespace Engine;

namespace {

using EaseFunc = float (*)(float);

struct NamedEase {
	const char* name;
	EaseFunc func;
};

constexpr NamedEase kEases[] = {
	{ "EaseInQuad", EaseInQuad }, { "EaseOutQuad", EaseOutQuad }, { "EaseInOutQuad", EaseInOutQuad },
	{ "EaseInCubic", EaseInCubic }, { "EaseOutCubic", EaseOutCubic }, { "EaseInOutCubic", EaseInOutCubic },
	{ "EaseInSine", EaseInSine }, { "EaseOutSine", EaseOutSine }, { "EaseInOutSine", EaseInOutSine },
	{ "EaseInBack", EaseInBack }, { "EaseOutBack", EaseOutBack },
};

} // namespace

TEST_CASE(Easing_StartsAtZeroAndEndsAtOne) {
	for (const NamedEase& ease : kEases) {
		CHECK_NEAR(ease.func(0.0f), 0.0, 1e-5);
		CHECK_NEAR(ease.func(1.0f), 1.0, 1e-5);
	}
}

TEST_CASE(Easing_ClampsOutsideRange) {
	for (const NamedEase& ease : kEases) {
		CHECK_NEAR(ease.func(-1.0f), 0.0, 1e-5);
		CHECK_NEAR(ease.func(2.0f), 1.0, 1e-5);
	}
}

TEST_CASE(Easing_InOutPassesHalfwayAtMiddle) {
	CHECK_NEAR(EaseInOutQuad(0.5f), 0.5, 1e-5);
	CHECK_NEAR(EaseInOutCubic(0.5f), 0.5, 1e-5);
	CHECK_NEAR(EaseInOutSine(0.5f), 0.5, 1e-5);
}

TEST_CASE(Easing_InIsSlowAndOutIsFastAtFirst) {
	CHECK(EaseInQuad(0.25f) < 0.25f);
	CHECK(EaseOutQuad(0.25f) > 0.25f);
	CHECK(EaseInCubic(0.25f) < EaseInQuad(0.25f));
	CHECK(EaseInSine(0.25f) < 0.25f);
	CHECK(EaseOutSine(0.25f) > 0.25f);
}

TEST_CASE(Easing_BackGoesOutsideRange) {
	CHECK(EaseInBack(0.2f) < 0.0f);  // 少し逆へ引く
	CHECK(EaseOutBack(0.8f) > 1.0f); // 少し越える
}
