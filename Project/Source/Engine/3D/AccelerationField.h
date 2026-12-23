#pragma once
#include "Math/AABB.h"
#include "Math/Vector3.h"

namespace Engine {

/// <summary>
/// 場（Field）: 範囲内にいるパーティクルに、加速度を与える領域（風・上昇気流など）。
/// ParticleManager::AddField で名前を付けて登録すると、毎フレームの Update で効く
/// </summary>
struct AccelerationField {
	Vector3 acceleration = { 0.0f, 0.0f, 0.0f };                         //!< 加速度
	AABB area = { { -1.0f, -1.0f, -1.0f }, { 1.0f, 1.0f, 1.0f } };       //!< 範囲
};

/// <summary>
/// 指定した位置が、場の範囲内にあるか
/// </summary>
[[nodiscard]] inline bool IsInField(const AccelerationField& field, const Vector3& position) {
	return IsInside(field.area, position);
}

} // namespace Engine
