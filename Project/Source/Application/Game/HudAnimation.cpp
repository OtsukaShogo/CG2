#include "HudAnimation.h"
#include <algorithm>
#include <cmath>

namespace Shooter {

namespace {

float Clamp01(float t) {
	return (std::clamp)(t, 0.0f, 1.0f);
}

float Lerp(float a, float b, float t) {
	return a + (b - a) * t;
}

} // namespace

float EaseOutCubic(float t) {
	const float u = 1.0f - Clamp01(t);
	return 1.0f - u * u * u;
}

float EaseInCubic(float t) {
	const float u = Clamp01(t);
	return u * u * u;
}

float EaseOutBack(float t) {
	// 越える量の、標準的な値（終わりの値を、約1割越える）
	constexpr float kOvershoot = 1.70158f;
	constexpr float kC3 = kOvershoot + 1.0f;
	const float u = Clamp01(t) - 1.0f;
	return 1.0f + kC3 * u * u * u + kOvershoot * u * u;
}

CountdownView EvaluateCountdown(float timeLeft, int countFrom) {
	CountdownView view;
	if (countFrom <= 0 || timeLeft <= 0.0f || timeLeft > static_cast<float>(countFrom)) {
		return view;
	}
	view.number = (std::clamp)(static_cast<int>(std::ceil(timeLeft)), 1, countFrom);
	// その数字を出してからの時間（0〜1秒）と、消えるまでの時間
	const float sinceShown = static_cast<float>(view.number) - timeLeft;
	const float untilHidden = 1.0f - sinceShown;

	// 出るとき: 大きく出て、弾みながら縮む（いったん、普通の大きさより少し小さくなってから戻る）
	const float in = Clamp01(sinceShown / CountdownAnim::kPopTime);
	view.scale = Lerp(CountdownAnim::kStartScale, 1.0f, EaseOutBack(in));
	view.alpha = EaseOutCubic(in);

	// 消えるとき: 縮みながら、薄くなる
	if (untilHidden < CountdownAnim::kOutTime) {
		const float out = 1.0f - untilHidden / CountdownAnim::kOutTime; // 0 → 1
		view.scale *= Lerp(1.0f, CountdownAnim::kEndScale, EaseInCubic(out));
		view.alpha *= 1.0f - EaseInCubic(out);
	}
	return view;
}

BannerView EvaluatePhaseBanner(float elapsed) {
	BannerView view;
	if (elapsed < 0.0f || elapsed >= BannerAnim::kTotalTime) {
		return view;
	}
	view.visible = true;
	if (elapsed < BannerAnim::kInTime) {
		// 出るとき: 小さく出て、弾みながら広がる
		const float in = elapsed / BannerAnim::kInTime;
		view.scale = Lerp(BannerAnim::kStartScale, 1.0f, EaseOutBack(in));
		view.alpha = EaseOutCubic(in);
	} else if (elapsed < BannerAnim::kInTime + BannerAnim::kHoldTime) {
		view.scale = 1.0f;
		view.alpha = 1.0f;
	} else {
		// 消えるとき: 広がりながら、薄くなる
		const float out = (elapsed - BannerAnim::kInTime - BannerAnim::kHoldTime) / BannerAnim::kOutTime;
		view.scale = Lerp(1.0f, BannerAnim::kEndScale, EaseOutCubic(out));
		view.alpha = 1.0f - EaseOutCubic(out);
	}
	return view;
}

} // namespace Shooter
