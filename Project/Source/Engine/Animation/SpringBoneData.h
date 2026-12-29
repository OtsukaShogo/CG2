#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "Math/Vector3.h"

namespace Engine {

/// <summary>
/// 揺れもの（スプリングボーン）の当たり判定の形
/// </summary>
enum class SpringColliderShape {
	kSphere,  //!< 球
	kCapsule, //!< カプセル（offset から tail までの線分に、半径を付けたもの）
};

/// <summary>
/// 揺れものの当たり判定（頭・胸・腕・脚などに付ける。髪やスカートが体を突き抜けないようにする）。
/// 位置は、node のローカル空間（このエンジンの座標に直したもの）
/// </summary>
struct SpringCollider {
	int32_t node = -1;
	SpringColliderShape shape = SpringColliderShape::kSphere;
	Vector3 offset = { 0.0f, 0.0f, 0.0f }; //!< 球の中心・カプセルの始まり
	Vector3 tail = { 0.0f, 0.0f, 0.0f };   //!< カプセルの終わり（球では使わない）
	float radius = 0.0f;
};

/// <summary>
/// 揺れる骨 1 本の設定（VRM の値）
/// </summary>
struct SpringJoint {
	int32_t node = -1;
	float hitRadius = 0.0f;                     //!< 当たり判定の半径（骨の先の球）
	float stiffness = 1.0f;                     //!< 硬さ（元の向きに戻る力）
	float gravityPower = 0.0f;                  //!< 重力の強さ
	Vector3 gravityDir = { 0.0f, -1.0f, 0.0f }; //!< 重力の向き（ワールド空間）
	float dragForce = 0.5f;                     //!< 空気抵抗（0〜1。大きいほど、揺れがすぐ収まる）
};

/// <summary>
/// 根元から先へ並んだ、揺れる骨の列（髪の 1 房・スカートの 1 列など）
/// </summary>
struct SpringChain {
	std::string name;
	std::vector<SpringJoint> joints; //!< 揺れる骨（根元から順。それぞれ、次の骨（最後は tailNode / tailOffset）の方へ向く）
	int32_t tailNode = -1;           //!< 最後の骨の先のノード（なければ -1。tailOffset を使う）
	Vector3 tailOffset = { 0.0f, 0.0f, 0.0f }; //!< tailNode がないとき、最後の骨のローカル空間での先の位置（0 なら、骨の向きに 7cm）
	std::vector<int32_t> colliders;  //!< 当たる当たり判定（SpringBoneData::colliders の番号）
	int32_t center = -1;             //!< 揺れの基準のノード（動きをこのノードから見て計算する。-1 ならワールド）
};

/// <summary>
/// モデルの揺れもの（VRM 1.0 の VRMC_springBone・VRM 0.x の secondaryAnimation を、同じ形に直したもの）
/// </summary>
struct SpringBoneData {
	std::vector<SpringCollider> colliders;
	std::vector<SpringChain> chains;

	[[nodiscard]] bool IsEmpty() const { return chains.empty(); }
};

} // namespace Engine
