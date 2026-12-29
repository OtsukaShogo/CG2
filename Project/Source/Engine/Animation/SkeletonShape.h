#pragma once
#include <vector>

#include "Asset/GltfLoader.h"
#include "Math/Matrix4x4.h"
#include "Math/Vector3.h"

namespace Engine {

class Animator;

/// <summary>
/// 骨 1 本の形（Blender の八面体の骨のように、根元から先へ伸びるひし形）。座標はワールド
/// </summary>
struct BoneShape {
	Vector3 head;   //!< 根元（骨の位置）
	Vector3 tail;   //!< 先（子の骨の位置。子がなければ、親からの向きに伸ばした位置）
	Vector3 axisX;  //!< ひし形の幅の向き 1（骨の向きと直角。長さは、太さの半分）
	Vector3 axisZ;  //!< ひし形の幅の向き 2（骨の向きと、axisX の両方と直角。長さは、太さの半分）
	float length = 0.0f; //!< 骨の長さ
};

/// <summary>
/// 今の姿勢の、骨の形を作る（骨として使われているノードだけ）。
/// 先は、子の骨のうち、骨の続きに近い向きのもの（人型の骨があれば、人型の骨を優先）。
/// いちばん太いところの太さは、Blender と同じく、骨の長さの 1 割
/// </summary>
/// <param name="animator">姿勢（Bind 済み）</param>
/// <param name="objectWorld">モデルのワールド行列</param>
/// <param name="humanBones">人型の骨の対応（なければ空）</param>
/// <param name="out">骨の形</param>
void BuildBoneShapes(const Animator& animator, const Matrix4x4& objectWorld, const std::vector<GltfHumanBone>& humanBones, std::vector<BoneShape>& out);

/// <summary>
/// ひし形のいちばん太いところの、根元からの割合（Blender と同じ）
/// </summary>
inline constexpr float kBoneWidestRatio = 0.1f;

} // namespace Engine
