#include "AnimationClip.h"

#include <algorithm>
#include <cmath>

namespace Engine {

namespace {

	Vector4 Lerp4(const Vector4& a, const Vector4& b, float t) {
		return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
	}

	Vector4 Add4(const Vector4& a, const Vector4& b) { return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w }; }

	Vector4 Scale4(const Vector4& a, float s) { return { a.x * s, a.y * s, a.z * s, a.w * s }; }

	// 回転として、長さを 1 にする（長さ 0 なら、回転なし）
	Vector4 NormalizeRotation(const Vector4& q) {
		const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
		if (length <= 1.0e-8f) {
			return { 0.0f, 0.0f, 0.0f, 1.0f };
		}
		return Scale4(q, 1.0f / length);
	}

	// 回転の Slerp（短いほうを回る）
	Vector4 SlerpRotation(const Vector4& a, const Vector4& b, float t) {
		Quaternion qb = ToQuaternion(b);
		if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f) {
			qb = { -qb.x, -qb.y, -qb.z, -qb.w }; // 短いほうを回るように、向きをそろえる
		}
		const Quaternion q = Slerp(ToQuaternion(a), qb, t);
		return { q.x, q.y, q.z, q.w };
	}

} // namespace

void AnimationClip::ComputeDuration() {
	duration = 0.0f;
	for (const AnimationChannel& channel : channels) {
		if (!channel.times.empty()) {
			duration = (std::max)(duration, channel.times.back());
		}
	}
}

Vector4 SampleAnimationChannel(const AnimationChannel& channel, float time) {
	const size_t count = channel.times.size();
	const bool cubic = channel.interpolation == AnimationInterpolation::kCubicSpline;
	const size_t stride = cubic ? 3 : 1;
	if (count == 0 || channel.values.size() < count * stride) {
		return { 0.0f, 0.0f, 0.0f, 0.0f };
	}
	const bool rotation = channel.path == AnimationPath::kRotation;
	auto valueAt = [&](size_t key) -> const Vector4& { return channel.values[key * stride + (cubic ? 1 : 0)]; };
	auto finish = [&](const Vector4& v) { return rotation ? NormalizeRotation(v) : v; };

	// 範囲の外は、端のキーの値
	if (count == 1 || time <= channel.times.front()) {
		return finish(valueAt(0));
	}
	if (time >= channel.times.back()) {
		return finish(valueAt(count - 1));
	}

	// time を挟む 2 つのキー（times[k] <= time < times[k + 1]）
	const size_t next = static_cast<size_t>(std::upper_bound(channel.times.begin(), channel.times.end(), time) - channel.times.begin());
	const size_t key = next - 1;
	const float t0 = channel.times[key];
	const float t1 = channel.times[next];
	const float span = t1 - t0;
	const float u = span > 0.0f ? (time - t0) / span : 0.0f;

	switch (channel.interpolation) {
	case AnimationInterpolation::kStep:
		return finish(valueAt(key));
	case AnimationInterpolation::kCubicSpline: {
		// エルミート曲線（glTF の決まり: 向きには、キーの間の時間を掛ける）
		const Vector4& v0 = valueAt(key);
		const Vector4& out0 = channel.values[key * 3 + 2];
		const Vector4& in1 = channel.values[next * 3 + 0];
		const Vector4& v1 = valueAt(next);
		const float u2 = u * u;
		const float u3 = u2 * u;
		Vector4 result = Scale4(v0, 2.0f * u3 - 3.0f * u2 + 1.0f);
		result = Add4(result, Scale4(out0, (u3 - 2.0f * u2 + u) * span));
		result = Add4(result, Scale4(v1, -2.0f * u3 + 3.0f * u2));
		result = Add4(result, Scale4(in1, (u3 - u2) * span));
		return finish(result);
	}
	case AnimationInterpolation::kLinear:
	default:
		return rotation ? SlerpRotation(valueAt(key), valueAt(next), u) : Lerp4(valueAt(key), valueAt(next), u);
	}
}

} // namespace Engine
