#pragma once
#include <memory>
#include <string>
#include <vector>

#include "Animation/AnimationClip.h"
#include "Asset/GltfLoader.h"

namespace Engine {

/// <summary>
/// アニメーションのファイル（.vrma、またはアニメーションの入った .glb / .gltf）を読んだもの。
/// アニメーションと一緒に、そのアニメーションが動かす骨格（ノード）と、人型の骨の対応を持つ。
/// モデルに当てるときは、RetargetAnimation でモデルの骨に合わせる（Model::GetClipsFor が、結果を覚えておく）
/// </summary>
struct AnimationSet {
	std::string path;                                         //!< 読んだファイル
	std::vector<GltfNode> nodes;                              //!< アニメーションが動かす骨格（読み込んだときの姿勢）
	std::vector<GltfHumanBone> humanBones;                    //!< 人型の骨の対応（VRMA のとき）
	std::vector<std::shared_ptr<const AnimationClip>> clips;  //!< アニメーション（このファイルの骨格のまま）
};

/// <summary>
/// 読んだ glTF から、アニメーションの部分を取り出す
/// </summary>
void MakeAnimationSet(GltfModelData&& data, const std::string& path, AnimationSet& out);

/// <summary>
/// 骨の名前から、人型の骨の対応を作る（Unreal のマネキン（Quaternius など）・Mixamo の名前。VRM ではないアニメーション用）。
/// 腰が見つからない・骨が少ないときは、空（名前で合わせる）
/// </summary>
[[nodiscard]] std::vector<GltfHumanBone> GuessHumanBones(const std::vector<GltfNode>& nodes);

/// <summary>
/// アニメーションのファイルを読む（.vrma / .glb / .gltf）
/// </summary>
/// <returns>読めて、アニメーションが 1つ以上あれば true</returns>
[[nodiscard]] bool LoadAnimationSet(const std::string& path, AnimationSet& out, std::string& error);

/// <summary>
/// 別のファイルのアニメーションを、モデルの骨に合わせる（リターゲット）。
/// ・両方に人型の骨の対応（VRM・VRMA）があれば、骨の名前で対応させ、読み込んだときの姿勢の違いを直す
///   （VRM の仕様の方法: 回転を、ワールドの向きでの回転に直してから、モデルの骨の向きに直す）。
///   腰（hips）の移動は、腰の高さの比で大きさを合わせる
/// ・どちらかに対応がなければ、ノードの名前で対応させ、値はそのまま使う（同じ骨格の、別のファイルのアニメーション）
/// </summary>
/// <param name="source">アニメーションのファイル</param>
/// <param name="clip">当てるアニメーション（source の clips のどれか）</param>
/// <param name="targetNodes">モデルのノード</param>
/// <param name="targetBones">モデルの人型の骨の対応</param>
/// <returns>モデルのノードを動かすアニメーション（対応する骨が 1つもなければ、チャンネルが空）</returns>
[[nodiscard]] std::shared_ptr<AnimationClip> RetargetAnimation(
	const AnimationSet& source,
	const AnimationClip& clip,
	const std::vector<GltfNode>& targetNodes,
	const std::vector<GltfHumanBone>& targetBones);

} // namespace Engine
