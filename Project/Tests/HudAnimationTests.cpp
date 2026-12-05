#include "TestFramework.h"
#include "Source/Application/Game/HudAnimation.h"
#include <algorithm>

using namespace Shooter;

TEST_CASE(HudAnimation_EasingsStartAtZeroAndEndAtOne) {
	CHECK_NEAR(EaseOutCubic(0.0f), 0.0, 1e-6);
	CHECK_NEAR(EaseOutCubic(1.0f), 1.0, 1e-6);
	CHECK_NEAR(EaseInCubic(0.0f), 0.0, 1e-6);
	CHECK_NEAR(EaseInCubic(1.0f), 1.0, 1e-6);
	CHECK_NEAR(EaseOutBack(0.0f), 0.0, 1e-5);
	CHECK_NEAR(EaseOutBack(1.0f), 1.0, 1e-5);
	// 範囲の外は、端に丸める
	CHECK_NEAR(EaseOutBack(-1.0f), 0.0, 1e-5);
	CHECK_NEAR(EaseOutCubic(2.0f), 1.0, 1e-6);
	// 速く動き出す・ゆっくり動き出す
	CHECK(EaseOutCubic(0.5f) > 0.5f);
	CHECK(EaseInCubic(0.5f) < 0.5f);
}

TEST_CASE(HudAnimation_EaseOutBackOvershootsBeforeSettling) {
	float peak = 0.0f;
	for (int i = 0; i <= 100; ++i) {
		peak = (std::max)(peak, EaseOutBack(static_cast<float>(i) / 100.0f));
	}
	CHECK(peak > 1.05f); // 終わりの値を越える
	CHECK(peak < 1.2f);
}

TEST_CASE(HudAnimation_CountdownHiddenOutsideLastSeconds) {
	CHECK(EvaluateCountdown(3.5f, 3).number == 0);
	CHECK(EvaluateCountdown(0.0f, 3).number == 0);
	CHECK(EvaluateCountdown(-0.2f, 3).number == 0);
	CHECK(EvaluateCountdown(1.0f, 0).number == 0);
}

TEST_CASE(HudAnimation_CountdownCountsDownBySeconds) {
	CHECK(EvaluateCountdown(3.0f, 3).number == 3);
	CHECK(EvaluateCountdown(2.4f, 3).number == 3);
	CHECK(EvaluateCountdown(2.0f, 3).number == 2);
	CHECK(EvaluateCountdown(1.5f, 3).number == 2);
	CHECK(EvaluateCountdown(0.5f, 3).number == 1);
	CHECK(EvaluateCountdown(0.01f, 3).number == 1);
	CHECK(EvaluateCountdown(4.5f, 5).number == 5);
}

TEST_CASE(HudAnimation_CountdownPopsInLargeThenSettlesThenShrinksOut) {
	// 出た瞬間: 大きく、透明
	const CountdownView shown = EvaluateCountdown(3.0f, 3);
	CHECK_NEAR(shown.scale, CountdownAnim::kStartScale, 1e-5);
	CHECK_NEAR(shown.alpha, 0.0, 1e-5);
	// 真ん中: 普通の大きさで、はっきり見える
	const CountdownView middle = EvaluateCountdown(2.5f, 3);
	CHECK_NEAR(middle.scale, 1.0, 1e-5);
	CHECK_NEAR(middle.alpha, 1.0, 1e-5);
	// 弾む途中で、普通の大きさより、いったん小さくなる
	float smallest = 10.0f;
	for (int i = 0; i <= 30; ++i) {
		smallest = (std::min)(smallest, EvaluateCountdown(3.0f - CountdownAnim::kPopTime * static_cast<float>(i) / 30.0f, 3).scale);
	}
	CHECK(smallest < 1.0f);
	// 次の数字に変わる直前: 縮んで、ほとんど透明
	const CountdownView leaving = EvaluateCountdown(2.001f, 3);
	CHECK(leaving.scale < 0.7f);
	CHECK(leaving.alpha < 0.05f);
}

TEST_CASE(HudAnimation_BannerShowsForItsTotalTime) {
	CHECK(!EvaluatePhaseBanner(-0.1f).visible);
	CHECK(!EvaluatePhaseBanner(BannerAnim::kTotalTime).visible);
	const BannerView start = EvaluatePhaseBanner(0.0f);
	CHECK(start.visible);
	CHECK_NEAR(start.scale, BannerAnim::kStartScale, 1e-5);
	CHECK_NEAR(start.alpha, 0.0, 1e-5);
	const BannerView hold = EvaluatePhaseBanner(BannerAnim::kInTime + BannerAnim::kHoldTime * 0.5f);
	CHECK_NEAR(hold.scale, 1.0, 1e-5);
	CHECK_NEAR(hold.alpha, 1.0, 1e-5);
	const BannerView leaving = EvaluatePhaseBanner(BannerAnim::kTotalTime - 0.001f);
	CHECK(leaving.scale > 1.2f);
	CHECK(leaving.alpha < 0.05f);
}
