#include "Easing.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine {

namespace {

float Clamp01(float t) {
	return (std::clamp)(t, 0.0f, 1.0f);
}

// 越える量の、標準的な値（終わりの値を、約1割越える）
constexpr float kBackOvershoot = 1.70158f;

} // namespace

float EaseInQuad(float t) {
	const float u = Clamp01(t);
	return u * u;
}

float EaseOutQuad(float t) {
	const float u = 1.0f - Clamp01(t);
	return 1.0f - u * u;
}

float EaseInOutQuad(float t) {
	const float u = Clamp01(t);
	return u < 0.5f ? 2.0f * u * u : 1.0f - 2.0f * (1.0f - u) * (1.0f - u);
}

float EaseInCubic(float t) {
	const float u = Clamp01(t);
	return u * u * u;
}

float EaseOutCubic(float t) {
	const float u = 1.0f - Clamp01(t);
	return 1.0f - u * u * u;
}

float EaseInOutCubic(float t) {
	const float u = Clamp01(t);
	if (u < 0.5f) {
		return 4.0f * u * u * u;
	}
	const float v = 1.0f - u;
	return 1.0f - 4.0f * v * v * v;
}

float EaseInSine(float t) {
	return 1.0f - std::cos(Clamp01(t) * std::numbers::pi_v<float> * 0.5f);
}

float EaseOutSine(float t) {
	return std::sin(Clamp01(t) * std::numbers::pi_v<float> * 0.5f);
}

float EaseInOutSine(float t) {
	return 0.5f - 0.5f * std::cos(Clamp01(t) * std::numbers::pi_v<float>);
}

float EaseInBack(float t) {
	const float u = Clamp01(t);
	return (kBackOvershoot + 1.0f) * u * u * u - kBackOvershoot * u * u;
}

float EaseOutBack(float t) {
	const float u = Clamp01(t) - 1.0f;
	return 1.0f + (kBackOvershoot + 1.0f) * u * u * u + kBackOvershoot * u * u;
}

} // namespace Engine
