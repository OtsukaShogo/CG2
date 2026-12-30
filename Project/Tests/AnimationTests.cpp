#include "TestFramework.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <sstream>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "Animation/AnimationClip.h"
#include "Animation/AnimationController.h"
#include "Animation/AnimationSet.h"
#include "Animation/ExpressionTimeline.h"
#include "Animation/Animator.h"
#include "Animation/SkeletonShape.h"
#include "Animation/SpringBone.h"
#include "Animation/SpringBoneProfile.h"
#include "Editor/AnimationControllerEditor.h"
#include "Editor/AssetCatalog.h"
#include "Editor/SpringBoneEditor.h"
#include "Asset/GltfLoader.h"
#include "Math/TransformMatrix.h"

using namespace Engine;

// 骨のアニメーション（キーの補間・姿勢の計算・骨の行列・glTF の読み込み）のテスト。GPU は使わない

namespace {

constexpr float kHalfSqrt2 = 0.70710678f;

AnimationChannel MakeChannel(AnimationPath path, AnimationInterpolation interpolation, std::vector<float> times, std::vector<Vector4> values, int32_t node = 0) {
	AnimationChannel channel;
	channel.node = node;
	channel.path = path;
	channel.interpolation = interpolation;
	channel.times = std::move(times);
	channel.values = std::move(values);
	return channel;
}

// 根元（高さ 1）と、その子（X に 1）の、2 本の骨
std::vector<GltfNode> MakeTwoBones() {
	std::vector<GltfNode> nodes(2);
	nodes[0].name = "Root";
	nodes[0].translate = { 0.0f, 1.0f, 0.0f };
	nodes[0].children = { 1 };
	nodes[1].name = "Child";
	nodes[1].parent = 0;
	nodes[1].translate = { 1.0f, 0.0f, 0.0f };
	for (GltfNode& node : nodes) {
		node.localMatrix = MakeAffineMatrixFromQuaternion(node.scale, node.rotate, node.translate);
	}
	nodes[0].worldMatrix = nodes[0].localMatrix;
	nodes[1].worldMatrix = Multiply(nodes[1].localMatrix, nodes[0].worldMatrix);
	return nodes;
}

// 根元を、Y 軸まわりに 0 秒で 0 度、1 秒で 90 度（このエンジンの回転の向き）回すアニメーション
std::shared_ptr<const AnimationClip> MakeTurnClip() {
	auto clip = std::make_shared<AnimationClip>();
	clip->name = "Turn";
	clip->channels.push_back(MakeChannel(AnimationPath::kRotation, AnimationInterpolation::kLinear,
		{ 0.0f, 1.0f }, { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, kHalfSqrt2, 0.0f, kHalfSqrt2 } }));
	clip->ComputeDuration();
	return clip;
}

Vector3 PositionOf(const Matrix4x4& m) { return { m.m[3][0], m.m[3][1], m.m[3][2] }; }

} // namespace

TEST_CASE(Animation_SampleLinearStepAndClamp) {
	const AnimationChannel linear = MakeChannel(AnimationPath::kTranslation, AnimationInterpolation::kLinear,
		{ 1.0f, 3.0f }, { { 0.0f, 0.0f, 0.0f, 0.0f }, { 4.0f, -2.0f, 8.0f, 0.0f } });
	CHECK_NEAR(SampleAnimationChannel(linear, 2.0f).x, 2.0f, 1e-6f);
	CHECK_NEAR(SampleAnimationChannel(linear, 2.5f).z, 6.0f, 1e-6f);
	CHECK_NEAR(SampleAnimationChannel(linear, 0.0f).x, 0.0f, 1e-6f); // 最初のキーより前
	CHECK_NEAR(SampleAnimationChannel(linear, 9.0f).y, -2.0f, 1e-6f); // 最後のキーより後

	const AnimationChannel step = MakeChannel(AnimationPath::kScale, AnimationInterpolation::kStep,
		{ 0.0f, 1.0f }, { { 1.0f, 1.0f, 1.0f, 0.0f }, { 2.0f, 2.0f, 2.0f, 0.0f } });
	CHECK_NEAR(SampleAnimationChannel(step, 0.99f).x, 1.0f, 1e-6f);
	CHECK_NEAR(SampleAnimationChannel(step, 1.0f).x, 2.0f, 1e-6f);

	// 回転は Slerp（半分の時間で 45 度）
	const AnimationChannel rotation = MakeChannel(AnimationPath::kRotation, AnimationInterpolation::kLinear,
		{ 0.0f, 1.0f }, { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, kHalfSqrt2, 0.0f, kHalfSqrt2 } });
	const Vector4 half = SampleAnimationChannel(rotation, 0.5f);
	CHECK_NEAR(half.y, std::sin(3.14159265f / 8.0f), 1e-5f);
	CHECK_NEAR(half.w, std::cos(3.14159265f / 8.0f), 1e-5f);

	// キーがない
	const AnimationChannel empty;
	CHECK_NEAR(SampleAnimationChannel(empty, 1.0f).x, 0.0f, 1e-6f);
}

TEST_CASE(Animation_SampleCubicSpline) {
	// 値 0 → 1、向きは 0（なめらかに始まり、なめらかに止まる）: 真ん中で 0.5、1/4 で 0.15625
	const AnimationChannel cubic = MakeChannel(AnimationPath::kTranslation, AnimationInterpolation::kCubicSpline,
		{ 0.0f, 2.0f },
		{ { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 },
		  { 0, 0, 0, 0 }, { 1, 0, 0, 0 }, { 0, 0, 0, 0 } });
	CHECK_NEAR(SampleAnimationChannel(cubic, 1.0f).x, 0.5f, 1e-6f);
	CHECK_NEAR(SampleAnimationChannel(cubic, 0.5f).x, 0.15625f, 1e-6f);
	CHECK_NEAR(SampleAnimationChannel(cubic, 2.0f).x, 1.0f, 1e-6f);

	// 出る向き 1（1 秒あたり 1）: 時間の幅 2 を掛けて使う
	const AnimationChannel tangent = MakeChannel(AnimationPath::kTranslation, AnimationInterpolation::kCubicSpline,
		{ 0.0f, 2.0f },
		{ { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 1, 0, 0, 0 },
		  { 0, 0, 0, 0 }, { 0, 0, 0, 0 }, { 0, 0, 0, 0 } });
	// u = 0.5: (u^3 - 2u^2 + u) * 2 = 0.25
	CHECK_NEAR(SampleAnimationChannel(tangent, 1.0f).x, 0.25f, 1e-6f);
}

TEST_CASE(Animation_AnimatorRestPoseMatchesLoader) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	GltfSkin skin;
	skin.joints = { 0, 1 };
	skin.inverseBindMatrices = { Inverse(nodes[0].worldMatrix), Inverse(nodes[1].worldMatrix) };

	Animator animator;
	CHECK(!animator.IsBound());
	animator.Bind(nodes, { skin });
	CHECK(animator.IsBound());
	CHECK(animator.GetNodeCount() == 2 && animator.GetSkinCount() == 1);
	CHECK(animator.GetParent(1) == 0 && animator.GetParent(0) == -1);
	CHECK(animator.IsJoint(0) && animator.IsJoint(1));

	// 再生していなければ、読み込んだときの姿勢（骨の行列は、すべて単位行列）
	const Vector3 child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, 1.0f, 1e-6f);
	CHECK_NEAR(child.y, 1.0f, 1e-6f);
	std::vector<Matrix4x4> matrices;
	animator.ComputeSkinMatrices(0, matrices);
	CHECK(matrices.size() == 2);
	for (const Matrix4x4& m : matrices) {
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				CHECK_NEAR(m.m[r][c], r == c ? 1.0f : 0.0f, 1e-5f);
			}
		}
	}
	animator.ComputeSkinMatrices(5, matrices);
	CHECK(matrices.empty()); // スキンの番号が範囲外
}

TEST_CASE(Animation_AnimatorPlaysAndLoops) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	animator.Play(MakeTurnClip(), true);
	CHECK_NEAR(animator.GetDuration(), 1.0f, 1e-6f);

	// 1 秒で、根元が 90 度回る: 子は (1, 1, 0) → (0, 1, -1)（Y 軸まわり、このエンジンの向き）
	animator.Update(1.0f - 1e-4f);
	Vector3 child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, 0.0f, 1e-3f);
	CHECK_NEAR(child.y, 1.0f, 1e-5f);
	CHECK_NEAR(child.z, -1.0f, 1e-3f);

	// ループ: 1.5 秒は 0.5 秒と同じ
	animator.SetTime(1.5f);
	CHECK_NEAR(animator.GetTime(), 0.5f, 1e-5f);
	animator.Evaluate();
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, kHalfSqrt2, 1e-4f);
	CHECK_NEAR(child.z, -kHalfSqrt2, 1e-4f);

	// 一時停止: 時間が進まない
	animator.SetPaused(true);
	animator.Update(0.3f);
	CHECK_NEAR(animator.GetTime(), 0.5f, 1e-5f);
	animator.SetPaused(false);

	// 逆再生（負の速さ）でも、ループの中に収まる
	animator.SetSpeed(-1.0f);
	animator.Update(0.75f);
	CHECK_NEAR(animator.GetTime(), 0.75f, 1e-5f);

	// ループしない: 最後で止まり、終わったことがわかる
	animator.SetSpeed(1.0f);
	animator.Play(MakeTurnClip(), false);
	CHECK(!animator.IsFinished());
	animator.Update(5.0f);
	CHECK_NEAR(animator.GetTime(), 1.0f, 1e-6f);
	CHECK(animator.IsFinished());

	// 止めると、読み込んだときの姿勢に戻る
	animator.Stop();
	CHECK(animator.GetClip() == nullptr);
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, 1.0f, 1e-6f);
	CHECK_NEAR(child.z, 0.0f, 1e-6f);
}

TEST_CASE(Animation_SkinMatricesMoveVerticesWithBones) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	GltfSkin skin;
	skin.joints = { 1 };
	skin.inverseBindMatrices = { Inverse(nodes[1].worldMatrix) };
	Animator animator;
	animator.Bind(nodes, { skin });
	animator.Play(MakeTurnClip(), false);
	animator.Update(1.0f);

	// 子の骨の先（バインドポーズで (2, 1, 0)）にある頂点は、根元が 90 度回ると (0, 1, -2) へ
	std::vector<Matrix4x4> matrices;
	animator.ComputeSkinMatrices(0, matrices);
	CHECK(matrices.size() == 1);
	if (matrices.size() == 1) {
		const Vector3 moved = Transform(Vector3{ 2.0f, 1.0f, 0.0f }, matrices[0]);
		CHECK_NEAR(moved.x, 0.0f, 1e-4f);
		CHECK_NEAR(moved.y, 1.0f, 1e-4f);
		CHECK_NEAR(moved.z, -2.0f, 1e-4f);
	}
}

namespace {

std::string EncodeBytes(const std::vector<uint8_t>& data) {
	static constexpr char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string result;
	for (size_t i = 0; i < data.size(); i += 3) {
		const uint32_t b0 = data[i];
		const uint32_t b1 = i + 1 < data.size() ? data[i + 1] : 0u;
		const uint32_t b2 = i + 2 < data.size() ? data[i + 2] : 0u;
		const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
		result.push_back(kTable[(triple >> 18) & 63]);
		result.push_back(kTable[(triple >> 12) & 63]);
		result.push_back(i + 1 < data.size() ? kTable[(triple >> 6) & 63] : '=');
		result.push_back(i + 2 < data.size() ? kTable[triple & 63] : '=');
	}
	return result;
}

std::vector<uint8_t> FloatsToBytes(const std::vector<float>& values) {
	std::vector<uint8_t> bytes(values.size() * sizeof(float));
	std::memcpy(bytes.data(), values.data(), bytes.size());
	return bytes;
}

} // namespace

TEST_CASE(Animation_LoadGltfAnimations) {
	// 時間 (0, 1)、位置 (0,0,1)→(0,0,3)、回転（Y 軸 90 度）、表情（weights）は読み飛ばす
	const std::vector<float> floats = {
		0.0f, 1.0f,                                   // 時間（8 バイト）
		0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 3.0f,           // 位置（24 バイト）
		0.0f, 0.0f, 0.0f, 1.0f, 0.0f, kHalfSqrt2, 0.0f, kHalfSqrt2, // 回転（32 バイト）
	};
	const std::vector<uint8_t> bytes = FloatsToBytes(floats);
	const std::string json =
		"{\"asset\":{\"version\":\"2.0\"},"
		"\"buffers\":[{\"byteLength\":64,\"uri\":\"data:application/octet-stream;base64," + EncodeBytes(bytes) + "\"}],"
		"\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":8},{\"buffer\":0,\"byteOffset\":8,\"byteLength\":24},{\"buffer\":0,\"byteOffset\":32,\"byteLength\":32}],"
		"\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},"
		"{\"bufferView\":1,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"},"
		"{\"bufferView\":2,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"}],"
		"\"nodes\":[{\"name\":\"Hips\"},{\"name\":\"Mat\",\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]}],"
		"\"animations\":[{\"name\":\"Walk\",\"samplers\":[{\"input\":0,\"output\":1},{\"input\":0,\"output\":2,\"interpolation\":\"STEP\"}],"
		"\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"translation\"}},{\"sampler\":1,\"target\":{\"node\":0,\"path\":\"rotation\"}},"
		"{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"weights\"}},{\"sampler\":0,\"target\":{\"node\":9,\"path\":\"translation\"}}]},"
		"{\"samplers\":[{\"input\":0,\"output\":1}],\"channels\":[{\"sampler\":0,\"target\":{\"node\":0,\"path\":\"scale\"}}]}]}";
	GltfModelData data;
	std::string error;
	// メッシュがなくても、アニメーションだけのファイルとして読める
	CHECK(ParseGltf(reinterpret_cast<const uint8_t*>(json.data()), json.size(), "", data, error));
	CHECK(data.primitives.empty());
	CHECK(data.animations.size() == 2);
	CHECK(data.nodes.size() == 2 && data.nodes[1].hasMatrix && !data.nodes[0].hasMatrix);
	CHECK(!data.warnings.empty()); // 表情の動きは、まだ使わない
	if (data.animations.size() != 2) {
		return;
	}
	const AnimationClip& walk = data.animations[0];
	CHECK(walk.name == "Walk");
	CHECK(walk.channels.size() == 2); // weights と、範囲外のノードは、とばす
	CHECK_NEAR(walk.duration, 1.0f, 1e-6f);
	CHECK(data.animations[1].name == "Animation1"); // 名前がなければ、番号から
	if (walk.channels.size() == 2) {
		const AnimationChannel& translation = walk.channels[0];
		CHECK(translation.path == AnimationPath::kTranslation && translation.interpolation == AnimationInterpolation::kLinear);
		CHECK_NEAR(SampleAnimationChannel(translation, 0.5f).z, -2.0f, 1e-6f); // Z を反転
		const AnimationChannel& rotation = walk.channels[1];
		CHECK(rotation.path == AnimationPath::kRotation && rotation.interpolation == AnimationInterpolation::kStep);
		CHECK_NEAR(SampleAnimationChannel(rotation, 1.0f).y, -kHalfSqrt2, 1e-6f); // 回転も、鏡に映した向き
	}

	// sampler の番号が範囲外なら、読めない
	const std::string broken =
		"{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{}],"
		"\"animations\":[{\"samplers\":[],\"channels\":[{\"sampler\":3,\"target\":{\"node\":0,\"path\":\"translation\"}}]}]}";
	error.clear();
	CHECK(!ParseGltf(reinterpret_cast<const uint8_t*>(broken.data()), broken.size(), "", data, error));
	CHECK(!error.empty());
}

namespace {

// 腰（Hips）と、その上の背骨（Spine）の 2 本の骨（腰の回転と、背骨の位置を指定する）
std::vector<GltfNode> MakeHipsSpine(const Vector3& hips, const Quaternion& hipsRotate, const Vector3& spine) {
	std::vector<GltfNode> nodes(2);
	nodes[0].name = "Hips";
	nodes[0].translate = hips;
	nodes[0].rotate = hipsRotate;
	nodes[0].children = { 1 };
	nodes[1].name = "Spine";
	nodes[1].parent = 0;
	nodes[1].translate = spine;
	for (GltfNode& node : nodes) {
		node.localMatrix = MakeAffineMatrixFromQuaternion(node.scale, node.rotate, node.translate);
	}
	nodes[0].worldMatrix = nodes[0].localMatrix;
	nodes[1].worldMatrix = Multiply(nodes[1].localMatrix, nodes[0].worldMatrix);
	return nodes;
}

// 腰を Z 軸まわりに 90 度傾け、腰を (0, 0, 1) 動かすアニメーション（VRMA と同じく、読み込んだときの回転はなし）
AnimationSet MakeTiltSet() {
	AnimationSet set;
	set.path = "test.vrma";
	set.nodes = MakeHipsSpine({ 0.0f, 1.0f, 0.0f }, Quaternion{}, { 0.0f, 0.5f, 0.0f });
	set.humanBones = { { "hips", 0 }, { "spine", 1 } };
	auto clip = std::make_shared<AnimationClip>();
	clip->name = "Tilt";
	clip->channels.push_back(MakeChannel(AnimationPath::kRotation, AnimationInterpolation::kLinear,
		{ 0.0f, 1.0f }, { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, kHalfSqrt2, kHalfSqrt2 } }, 0));
	clip->channels.push_back(MakeChannel(AnimationPath::kTranslation, AnimationInterpolation::kLinear,
		{ 0.0f, 1.0f }, { { 0.0f, 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 1.0f, 0.0f } }, 0));
	clip->channels.push_back(MakeChannel(AnimationPath::kTranslation, AnimationInterpolation::kLinear,
		{ 0.0f, 1.0f }, { { 0.0f, 0.5f, 0.0f, 0.0f }, { 0.0f, 0.9f, 0.0f, 0.0f } }, 1)); // 背骨の移動（人型では使わない）
	clip->ComputeDuration();
	set.clips.push_back(clip);
	return set;
}

// 骨のワールドの位置（アニメーションの最後の姿勢）
Vector3 PosedPosition(const std::vector<GltfNode>& nodes, std::shared_ptr<const AnimationClip> clip, size_t node) {
	Animator animator;
	animator.Bind(nodes, {});
	animator.Play(std::move(clip), false);
	animator.Update(1.0f);
	return PositionOf(animator.GetNodeWorlds()[node]);
}

} // namespace

TEST_CASE(Animation_RetargetHumanoidKeepsWorldMotion) {
	const AnimationSet set = MakeTiltSet();
	// アニメーションの側での動き: 腰から背骨への向き
	const Vector3 sourceHips = PosedPosition(set.nodes, set.clips[0], 0);
	const Vector3 sourceSpine = PosedPosition(set.nodes, set.clips[0], 1);
	// （背骨の移動は、人型では使わないので、向きだけを比べる）
	const Vector3 sourceOffset = Normalize(Vector3{ sourceSpine.x - sourceHips.x, sourceSpine.y - sourceHips.y, sourceSpine.z - sourceHips.z });
	CHECK_NEAR(std::fabs(sourceOffset.x), 1.0f, 1e-4f); // 90 度傾いて、横を向いている

	// モデル: 腰が 2 倍の高さで、読み込んだときに Y 軸まわりに 90 度回っている（VRoid のように、骨に回転がある）
	const std::vector<GltfNode> target = MakeHipsSpine({ 0.0f, 2.0f, 0.0f }, { 0.0f, kHalfSqrt2, 0.0f, kHalfSqrt2 }, { 0.0f, 1.0f, 0.0f });
	const std::vector<GltfHumanBone> bones = { { "spine", 1 }, { "hips", 0 } };
	const std::shared_ptr<AnimationClip> retargeted = RetargetAnimation(set, *set.clips[0], target, bones);
	CHECK(retargeted->name == "Tilt");
	CHECK(retargeted->channels.size() == 2); // 腰の回転と、腰の移動（背骨の移動は使わない）
	CHECK_NEAR(retargeted->duration, 1.0f, 1e-6f);

	// ワールドで同じ向きに傾く（長さは、モデルの背骨の長さ 1）
	const Vector3 targetHips = PosedPosition(target, retargeted, 0);
	const Vector3 targetSpine = PosedPosition(target, retargeted, 1);
	CHECK_NEAR(targetSpine.x - targetHips.x, sourceOffset.x, 1e-4f);
	CHECK_NEAR(targetSpine.y - targetHips.y, sourceOffset.y, 1e-4f);
	CHECK_NEAR(targetSpine.z - targetHips.z, sourceOffset.z, 1e-4f);
	// 腰の移動は、腰の高さの比（2 倍）で大きくなる
	CHECK_NEAR(targetHips.y, 2.0f, 1e-4f);
	CHECK_NEAR(targetHips.z, 2.0f, 1e-4f);

	// 同じ骨格・同じ姿勢なら、そのまま
	const std::shared_ptr<AnimationClip> same = RetargetAnimation(set, *set.clips[0], set.nodes, set.humanBones);
	const Vector3 sameSpine = PosedPosition(set.nodes, same, 1);
	CHECK_NEAR(sameSpine.x - sourceHips.x, sourceOffset.x * 0.5f, 1e-5f);
	CHECK_NEAR(sameSpine.y - sourceHips.y, sourceOffset.y * 0.5f, 1e-5f);

	// 骨の対応がない骨は、とばす
	const std::shared_ptr<AnimationClip> none = RetargetAnimation(set, *set.clips[0], target, { { "head", 1 } });
	CHECK(none->channels.empty());
}

TEST_CASE(Animation_RetargetByNodeNameWithoutHumanoid) {
	AnimationSet set = MakeTiltSet();
	set.humanBones.clear(); // 人型の対応がない: ノードの名前で対応させ、値はそのまま
	std::vector<GltfNode> target = MakeHipsSpine({ 0.0f, 3.0f, 0.0f }, Quaternion{}, { 0.0f, 0.5f, 0.0f });
	target.insert(target.begin(), GltfNode{}); // 番号がずれても、名前で対応する
	target[0].name = "Root";
	target[1].parent = -1;
	target[2].parent = 1;
	const std::shared_ptr<AnimationClip> retargeted = RetargetAnimation(set, *set.clips[0], target, {});
	CHECK(retargeted->channels.size() == 3);
	if (retargeted->channels.size() == 3) {
		CHECK(retargeted->channels[0].node == 1 && retargeted->channels[2].node == 2);
		CHECK_NEAR(SampleAnimationChannel(retargeted->channels[1], 1.0f).z, 1.0f, 1e-6f); // 値はそのまま（大きさを合わせない）
	}
}

TEST_CASE(Animation_HumanBonesFromVrmFiles) {
	// VRM 0.x: 骨の対応は配列。親指の名前は、VRM 1.0 の名前に直す
	const std::string vrm0 =
		"{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"a\"},{\"name\":\"b\"},{\"name\":\"c\"}],"
		"\"extensions\":{\"VRM\":{\"humanoid\":{\"humanBones\":[{\"bone\":\"hips\",\"node\":0},{\"bone\":\"leftThumbProximal\",\"node\":1},"
		"{\"bone\":\"leftThumbIntermediate\",\"node\":2},{\"bone\":\"head\",\"node\":9}]}}},"
		"\"animations\":[{\"samplers\":[],\"channels\":[]}]}";
	GltfModelData data;
	std::string error;
	// アニメーションもメッシュもないので読めないが、骨の対応は読んでいる
	(void)ParseGltf(reinterpret_cast<const uint8_t*>(vrm0.data()), vrm0.size(), "", data, error);
	CHECK(data.humanBones.size() == 3); // 範囲外のノードは、とばす
	if (data.humanBones.size() == 3) {
		CHECK(data.humanBones[0].name == "hips" && data.humanBones[0].node == 0);
		CHECK(data.humanBones[1].name == "leftThumbMetacarpal");
		CHECK(data.humanBones[2].name == "leftThumbProximal");
	}

	// VRMA（VRM 1.0 と同じ形）
	const std::string vrma =
		"{\"asset\":{\"version\":\"2.0\"},\"nodes\":[{\"name\":\"h\"}],"
		"\"extensions\":{\"VRMC_vrm_animation\":{\"humanoid\":{\"humanBones\":{\"hips\":{\"node\":0}}}}}}";
	error.clear();
	(void)ParseGltf(reinterpret_cast<const uint8_t*>(vrma.data()), vrma.size(), "", data, error);
	CHECK(data.humanBones.size() == 1 && data.humanBones[0].name == "hips");

	// .vrma は、アニメーションの素材
	CHECK(AssetCatalog::KindOf(AssetCatalog::ToPath("Resource/Animation/Walk.vrma")) == AssetKind::kAnimation);
	// 「Animation」フォルダの .glb は、アニメーション（ほかの場所の .glb は、モデル）
	CHECK(AssetCatalog::KindOf(AssetCatalog::ToPath("Resource/Animation/Quaternius/UAL1_Standard.glb")) == AssetKind::kAnimation);
	CHECK(AssetCatalog::KindOf(AssetCatalog::ToPath("Resource/Model/Robot.glb")) == AssetKind::kModel);
	CHECK(std::string(AssetCatalog::KindName(AssetKind::kAnimation)) == "アニメーション");

	// アニメーションの入っていないファイルは、アニメーションとして読めない
	AnimationSet set;
	error.clear();
	CHECK(!LoadAnimationSet("no/such/file.vrma", set, error));
	CHECK(!error.empty());
}

namespace {

// 根元を、ずっと同じ角度（Y 軸まわり）にしておくアニメーション
std::shared_ptr<const AnimationClip> MakeHoldClip(const std::string& name, float degrees, float duration = 1.0f) {
	const float half = degrees * 3.14159265f / 360.0f;
	const Vector4 rotation = { 0.0f, std::sin(half), 0.0f, std::cos(half) };
	auto clip = std::make_shared<AnimationClip>();
	clip->name = name;
	clip->channels.push_back(MakeChannel(AnimationPath::kRotation, AnimationInterpolation::kLinear, { 0.0f, duration }, { rotation, rotation }));
	clip->ComputeDuration();
	return clip;
}

const char* kControllerJson = R"({
	"states": [
		{ "name": "Idle", "clip": "Idle" },
		{ "name": "Wave", "clip": "Wave", "loop": false, "events": [ { "time": 0.5, "name": "Hit" } ] },
		{ "name": "Run", "clip": "Run", "speed": 2.0 }
	],
	"start": "Idle",
	"parameters": [
		{ "name": "Wave", "type": "trigger" },
		{ "name": "Speed", "type": "float", "value": 0 },
		{ "name": "Guard", "type": "bool", "value": false }
	],
	"transitions": [
		{ "from": "Idle", "to": "Wave", "fade": 0, "conditions": [ { "param": "Wave" } ] },
		{ "from": "Wave", "to": "Idle", "fade": 0, "exitTime": 1.0 },
		{ "from": "Any", "to": "Run", "fade": 0, "conditions": [ { "param": "Speed", "op": ">", "value": 0.5 }, { "param": "Guard", "value": false } ] },
		{ "from": "Run", "to": "Idle", "fade": 0, "conditions": [ { "param": "Speed", "op": "<=", "value": 0.5 } ] }
	],
	"keys": [ { "key": "Space", "trigger": "Wave" } ]
})";

} // namespace

TEST_CASE(Animation_CrossFadeBlendsPoses) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	animator.Play(MakeHoldClip("Zero", 0.0f), true);
	animator.CrossFade(MakeHoldClip("Ninety", 90.0f), 1.0f, true);
	CHECK(animator.IsFading());
	// 切り替えの始め: まだ前のアニメーションの姿勢
	Vector3 child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, 1.0f, 1e-4f);
	// 半分: なめらかに混ぜて、ちょうど 45 度
	animator.Update(0.5f);
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, kHalfSqrt2, 1e-3f);
	CHECK_NEAR(child.z, -kHalfSqrt2, 1e-3f);
	// 終わり: 新しいアニメーションだけ
	animator.Update(0.6f);
	CHECK(!animator.IsFading());
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, 0.0f, 1e-3f);
	CHECK_NEAR(child.z, -1.0f, 1e-3f);
	// 時間 0 の切り替えは、すぐに切り替える
	animator.CrossFade(MakeHoldClip("Zero", 0.0f), 0.0f, true);
	CHECK(!animator.IsFading());
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, 1.0f, 1e-4f);
}

TEST_CASE(Animation_EventsFireAtTheirTime) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	animator.Play(MakeTurnClip(), true);
	animator.SetEvents({ { 0.0f, "Start" }, { 0.5f, "Mid" } });
	// 始めたときは、時間 0 のイベントも起きる
	animator.Update(0.25f);
	CHECK(animator.GetFiredEvents() == std::vector<std::string>{ "Start" });
	animator.Update(0.5f); // 0.25 → 0.75
	CHECK(animator.GetFiredEvents() == std::vector<std::string>{ "Mid" });
	animator.Update(0.5f); // 0.75 → 1.25（ループして 0.25）
	CHECK(animator.GetFiredEvents() == std::vector<std::string>{ "Start" });
	animator.Update(0.1f); // 何もない
	CHECK(animator.GetFiredEvents().empty());
	// 一時停止中は起きない
	animator.SetPaused(true);
	animator.Update(1.0f);
	CHECK(animator.GetFiredEvents().empty());
	animator.SetPaused(false);

	// ループしない: 最後のイベントは 1 回だけ
	animator.Play(MakeTurnClip(), false);
	animator.SetEvents({ { 1.0f, "End" } });
	animator.Update(5.0f);
	CHECK(animator.GetFiredEvents() == std::vector<std::string>{ "End" });
	animator.Update(1.0f);
	CHECK(animator.GetFiredEvents().empty());

	// 逆再生でも、通り過ぎたイベントは起きる
	animator.Play(MakeTurnClip(), true);
	animator.SetEvents({ { 0.5f, "Mid" } });
	animator.SetTime(0.75f);
	animator.SetSpeed(-1.0f);
	animator.Update(0.5f); // 0.75 → 0.25
	CHECK(animator.GetFiredEvents() == std::vector<std::string>{ "Mid" });
}

TEST_CASE(Animation_ControllerParsesAndRejectsMistakes) {
	AnimationControllerDefinition definition;
	std::string error;
	CHECK(ParseAnimationController(kControllerJson, definition, error));
	CHECK(error.empty());
	CHECK(definition.states.size() == 3);
	CHECK(definition.start == "Idle");
	CHECK(definition.parameters.size() == 3);
	CHECK(definition.transitions.size() == 4);
	CHECK(definition.keys.size() == 1 && definition.keys[0].key == "Space");
	if (const AnimationStateDefinition* wave = definition.FindState("Wave")) {
		CHECK(!wave->loop);
		CHECK(wave->events.size() == 1 && wave->events[0].name == "Hit");
	} else {
		CHECK(false);
	}
	if (definition.transitions.size() == 4) {
		CHECK(definition.transitions[2].from == "Any");
		CHECK(definition.transitions[2].conditions.size() == 2);
		CHECK(definition.transitions[2].conditions[0].op == AnimationConditionOp::kGreater);
		CHECK(definition.transitions[2].conditions[1].op == AnimationConditionOp::kIsFalse);
		CHECK_NEAR(definition.transitions[1].exitTime, 1.0f, 1e-6f);
	}

	// まちがい: 理由が返る
	const char* mistakes[] = {
		R"({ "states": [] })",                                                             // 状態がない
		R"({ "states": [ { "name": "A" }, { "name": "A" } ] })",                           // 同じ名前
		R"({ "states": [ { "name": "A" } ], "start": "B" })",                              // 最初の状態がない
		R"({ "states": [ { "name": "A" } ], "transitions": [ { "from": "A", "to": "C", "exitTime": 1 } ] })", // 行き先がない
		R"({ "states": [ { "name": "A" } ], "transitions": [ { "to": "A", "conditions": [ { "param": "X" } ] } ] })", // 値がない
		R"({ "states": [ { "name": "A" } ], "parameters": [ { "name": "X", "type": "float" } ], "transitions": [ { "to": "A", "conditions": [ { "param": "X", "op": "=>" } ] } ] })", // op がわからない
		R"({ "states": [ { "name": "A" }, { "name": "B" } ], "transitions": [ { "from": "A", "to": "B" } ] })", // 条件も exitTime もない
		R"({ "states": [ { "name": "A" } ], "parameters": [ { "name": "X", "type": "int" } ] })", // 型がわからない
		R"({ "states": )",                                                                 // JSON がこわれている
	};
	for (const char* json : mistakes) {
		AnimationControllerDefinition bad;
		error.clear();
		CHECK(!ParseAnimationController(json, bad, error));
		CHECK(!error.empty());
	}
	// ファイルがない
	error.clear();
	CHECK(!LoadAnimationController("no/such/file.controller.json", definition, error));
	CHECK(!error.empty());
	// コントローラーの設定ファイルは、素材の種類として見分ける
	CHECK(AssetCatalog::KindOf(AssetCatalog::ToPath("Resource/Animation/Sora.controller.json")) == AssetKind::kAnimationController);
	CHECK(AssetCatalog::KindOf(AssetCatalog::ToPath("Resource/Data/params.json")) != AssetKind::kAnimationController);
}

TEST_CASE(Animation_ControllerSwitchesStates) {
	AnimationControllerDefinition definition;
	std::string error;
	CHECK(ParseAnimationController(kControllerJson, definition, error));
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	AnimationController controller;
	int resolved = 0;
	controller.Setup(definition, &animator, [&resolved](const std::string& file, const std::string& clip) -> std::shared_ptr<const AnimationClip> {
		CHECK(file.empty());
		++resolved;
		if (clip == "Idle") { return MakeHoldClip("Idle", 0.0f); }
		if (clip == "Wave") { return MakeHoldClip("Wave", 90.0f); }
		return nullptr; // Run は見つからない（注意が出る）
	});
	CHECK(resolved == 3);
	CHECK(controller.GetWarnings().size() == 1);
	CHECK(controller.GetStateName() == "Idle");

	// トリガーで Wave へ。使ったトリガーは戻る
	controller.Update(0.1f);
	CHECK(controller.GetStateName() == "Idle");
	controller.SetTrigger("Wave");
	controller.Update(0.1f);
	CHECK(controller.GetStateName() == "Wave");
	CHECK(!controller.GetBool("Wave"));
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[1]).z, -1.0f, 1e-3f); // Wave の姿勢（90 度）

	// Wave の途中でイベント、最後まで行ったら Idle に戻る（exitTime 1.0）
	controller.Update(0.5f); // 0.1 → 0.6
	CHECK(controller.GetFiredEvents() == std::vector<std::string>{ "Hit" });
	CHECK(controller.GetStateName() == "Wave");
	controller.Update(0.5f); // 1.1 秒まで進む
	controller.Update(0.0f); // 進み終わったので、切り替わる
	CHECK(controller.GetStateName() == "Idle");
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[1]).x, 1.0f, 1e-3f);

	// Any から: 値の条件（Speed > 0.5 かつ Guard がオフ）
	controller.SetFloat("Speed", 1.0f);
	controller.SetBool("Guard", true);
	controller.Update(0.1f);
	CHECK(controller.GetStateName() == "Idle");
	controller.SetBool("Guard", false);
	controller.Update(0.1f);
	CHECK(controller.GetStateName() == "Run");
	CHECK_NEAR(animator.GetSpeed(), 2.0f, 1e-6f); // 状態の速さ
	controller.Update(0.1f);
	CHECK(controller.GetStateName() == "Run"); // 今の状態へ戻るだけの Any は使わない
	CHECK(controller.GetStateTime() > 0.15f);   // 最初からやり直してもいない
	CHECK(controller.GetStateTime() > 0.0f);
	controller.SetFloat("Speed", 0.2f);
	controller.Update(0.1f);
	CHECK(controller.GetStateName() == "Idle");

	// 直接切り替える
	CHECK(controller.ChangeState("Wave", 0.0f));
	CHECK(controller.GetStateName() == "Wave");
	CHECK(!controller.ChangeState("NoSuchState"));
	// ない値は、無視する
	controller.SetTrigger("NoSuchTrigger");
	CHECK(!controller.GetBool("NoSuchTrigger"));
	CHECK_NEAR(controller.GetFloat("NoSuchFloat"), 0.0f, 1e-6f);

	// 今の状態への Any のトリガーは、使うだけ（残しておいて、あとで急に切り替わったりしない）
	AnimationControllerDefinition loop;
	CHECK(ParseAnimationController(R"({ "states": [ { "name": "A" }, { "name": "B", "loop": false } ],
		"parameters": [ { "name": "ToB" } ],
		"transitions": [ { "to": "B", "fade": 0, "conditions": [ { "param": "ToB" } ] }, { "from": "B", "to": "A", "fade": 0, "exitTime": 1 } ] })", loop, error));
	AnimationController second;
	second.Setup(loop, &animator, [](const std::string&, const std::string&) { return MakeHoldClip("Hold", 0.0f); });
	second.SetTrigger("ToB");
	second.Update(0.5f);
	CHECK(second.GetStateName() == "B");
	second.SetTrigger("ToB"); // B のうちに、もう一度
	second.Update(0.6f);
	CHECK(second.GetStateName() == "B");
	CHECK(!second.GetBool("ToB"));
	second.Update(0.0f); // 最後まで行ったので A へ
	CHECK(second.GetStateName() == "A");
	second.Update(0.1f); // トリガーは残っていないので、A のまま
	CHECK(second.GetStateName() == "A");
}

TEST_CASE(Animation_BoneShapesPointToChildren) {
	// 根元（高さ 1）→ 子（X に 1）→ 孫（X にさらに 1）
	std::vector<GltfNode> nodes = MakeTwoBones();
	nodes.resize(3);
	nodes[1].children = { 2 };
	nodes[2].name = "Tip";
	nodes[2].parent = 1;
	nodes[2].translate = { 1.0f, 0.0f, 0.0f };
	nodes[2].localMatrix = MakeAffineMatrixFromQuaternion(nodes[2].scale, nodes[2].rotate, nodes[2].translate);
	nodes[2].worldMatrix = Multiply(nodes[2].localMatrix, nodes[1].worldMatrix);
	GltfSkin skin;
	skin.joints = { 0, 1, 2 };
	skin.inverseBindMatrices = { Inverse(nodes[0].worldMatrix), Inverse(nodes[1].worldMatrix), Inverse(nodes[2].worldMatrix) };
	Animator animator;
	animator.Bind(nodes, { skin });
	std::vector<BoneShape> shapes;
	BuildBoneShapes(animator, MakeIdentity4x4(), {}, shapes);
	CHECK(shapes.size() == 3);
	if (shapes.size() == 3) {
		// 根元の骨は、子へ向かう
		CHECK_NEAR(shapes[0].head.y, 1.0f, 1e-5f);
		CHECK_NEAR(shapes[0].tail.x, 1.0f, 1e-5f);
		CHECK_NEAR(shapes[0].length, 1.0f, 1e-5f);
		// 先の骨（子がない）は、親からの向きに、親の半分だけ伸ばす
		CHECK_NEAR(shapes[2].head.x, 2.0f, 1e-5f);
		CHECK_NEAR(shapes[2].tail.x, 2.5f, 1e-4f);
		// 幅の向きは、骨の向きと直角で、長さは太さの半分（骨の長さの 1 割）
		for (const BoneShape& bone : shapes) {
			const Vector3 d = { bone.tail.x - bone.head.x, bone.tail.y - bone.head.y, bone.tail.z - bone.head.z };
			CHECK_NEAR(d.x * bone.axisX.x + d.y * bone.axisX.y + d.z * bone.axisX.z, 0.0f, 1e-4f);
			CHECK_NEAR(d.x * bone.axisZ.x + d.y * bone.axisZ.y + d.z * bone.axisZ.z, 0.0f, 1e-4f);
			const float width = std::sqrt(bone.axisX.x * bone.axisX.x + bone.axisX.y * bone.axisX.y + bone.axisX.z * bone.axisX.z);
			CHECK_NEAR(width, bone.length * kBoneWidestRatio, 1e-4f);
		}
	}
	// モデルのワールド行列（2 倍・移動）が効く
	BuildBoneShapes(animator, MakeAffineMatrix({ 2.0f, 2.0f, 2.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 5.0f }), {}, shapes);
	if (shapes.size() == 3) {
		CHECK_NEAR(shapes[0].head.y, 2.0f, 1e-5f);
		CHECK_NEAR(shapes[0].head.z, 5.0f, 1e-5f);
		CHECK_NEAR(shapes[0].length, 2.0f, 1e-5f);
	}
}

TEST_CASE(Animation_ShippedControllerIsValid) {
	// リポジトリに入れてある切り替えの例（Resource/Animation/Sora.controller.json）は、読めて、使うファイルがそろっている
	// （Locomotion.controller.json は、Quaternius の歩く・走るを値で混ぜる例）
	const std::filesystem::path projectDir = std::filesystem::path(__FILE__).parent_path().parent_path();
	for (const char* name : { "Resource/Animation/Sora.controller.json", "Resource/Animation/Locomotion.controller.json" }) {
		const std::string path = (projectDir / name).string();
		AnimationControllerDefinition definition;
		std::string error;
		CHECK(LoadAnimationController(path, definition, error));
		CHECK(error.empty());
		CHECK(!definition.states.empty());
		for (const AnimationStateDefinition& state : definition.states) {
			CHECK(state.file.empty() || std::filesystem::exists(projectDir / state.file));
			for (const AnimationStateDefinition::BlendClip& clip : state.blendClips) {
				CHECK(clip.file.empty() || std::filesystem::exists(projectDir / clip.file));
			}
		}
		for (const AnimationKeyBinding& binding : definition.keys) {
			CHECK(definition.FindParameter(binding.trigger) != nullptr);
		}
	}
}

namespace {

// テストの間だけ、作業フォルダを一時フォルダに移す（保存したファイルが、リポジトリに残らないように）
class ScopedControllerTempDirectory {
public:
	ScopedControllerTempDirectory() {
		previous_ = std::filesystem::current_path();
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		path_ = std::filesystem::temp_directory_path() / ("CG2ControllerTests_" + std::to_string(stamp));
		std::filesystem::create_directories(path_);
		std::filesystem::current_path(path_);
	}
	~ScopedControllerTempDirectory() {
		std::error_code ec;
		std::filesystem::current_path(previous_, ec);
		std::filesystem::remove_all(path_, ec);
	}
	ScopedControllerTempDirectory(const ScopedControllerTempDirectory&) = delete;
	ScopedControllerTempDirectory& operator=(const ScopedControllerTempDirectory&) = delete;

private:
	std::filesystem::path previous_;
	std::filesystem::path path_;
};

} // namespace

TEST_CASE(Animation_ControllerWriteRoundTrip) {
	AnimationControllerDefinition definition;
	std::string error;
	CHECK(ParseAnimationController(kControllerJson, definition, error));
	definition.transitions[0].fade = 0.3f;
	const std::string text = WriteAnimationController(definition);
	// 書いたものを読むと、同じものになる
	AnimationControllerDefinition again;
	CHECK(ParseAnimationController(text, again, error));
	CHECK(WriteAnimationController(again) == text);
	CHECK(again.states.size() == 3 && again.parameters.size() == 3 && again.transitions.size() == 4 && again.keys.size() == 1);
	if (again.transitions.size() == 4 && again.states.size() == 3) {
		CHECK_NEAR(again.transitions[0].fade, 0.3f, 1e-6f);
		CHECK(again.transitions[1].exitTime == 1.0f);
		CHECK(again.transitions[0].exitTime < 0.0f); // 書いていないものは、使わないまま
		CHECK(again.transitions[2].conditions[0].op == AnimationConditionOp::kGreater);
		CHECK(again.transitions[2].conditions[1].op == AnimationConditionOp::kIsFalse);
		CHECK(!again.states[1].loop);
		CHECK_NEAR(again.states[2].speed, 2.0f, 1e-6f);
		CHECK(again.states[1].events.size() == 1 && again.states[1].events[0].name == "Hit");
	}
	// float は短い形で書く（0.30000001192... ではなく 0.3）
	CHECK(text.find("\"fade\":0.3,") != std::string::npos);
	CHECK(text.find("0.30000") == std::string::npos);
	// 1つのもの（状態・切り替えなど）が 1行
	CHECK(text.find("\n\t\t{\"name\":\"Idle\",\"clip\":\"Idle\",\"loop\":true}") != std::string::npos);
}

TEST_CASE(Animation_ControllerReadKeepsUnfinishedWork) {
	// 書いている途中（ない状態への切り替え・名前のない値・キーなし）でも、エディタでは読める
	const char* unfinished = R"({ "states": [ { "name": "A" }, { "name": "A" } ],
		"parameters": [ { "name": "" }, { "name": "Kind", "type": "int" } ],
		"transitions": [ { "from": "A", "to": "Missing" }, { "to": "A", "conditions": [ { "param": "Nothing", "op": "=>" } ] } ],
		"keys": [ { "key": "", "trigger": "Kind" } ] })";
	AnimationControllerDefinition definition;
	std::string error;
	std::vector<std::string> issues;
	CHECK(ReadAnimationController(unfinished, definition, error, &issues));
	CHECK(definition.states.size() == 2);
	CHECK(definition.parameters.size() == 2);
	CHECK(definition.transitions.size() == 2);
	CHECK(definition.keys.size() == 1);
	CHECK(issues.size() == 2); // わからない type と op
	const std::vector<std::string> invalid = ValidateAnimationController(definition);
	// 同じ名前の状態・名前のない値・行き先がない・条件も exitTime もない・ない値の条件・キーがない
	CHECK(invalid.size() >= 6);
	// ゲームで使うときは、読まない（理由とまちがいの数が返る）
	CHECK(!ParseAnimationController(unfinished, definition, error));
	CHECK(error.find("ほかに") != std::string::npos);
	// JSON がこわれているときは、エディタでも読めない
	CHECK(!ReadAnimationController("{ \"states\": [", definition, error));
	// 状態の名前に "Any" は使えない
	AnimationControllerDefinition any;
	any.states.push_back({});
	any.states[0].name = kAnyState;
	any.start = kAnyState;
	CHECK(!ValidateAnimationController(any).empty());
}

TEST_CASE(Animation_ControllerSaveAndNotify) {
	ScopedControllerTempDirectory temp;
	AnimationControllerDefinition definition;
	std::string error;
	CHECK(ParseAnimationController(kControllerJson, definition, error));
	const std::string path = "Resource/Animation/Test.controller.json";
	const uint64_t before = GetAnimationControllerRevision(path);
	CHECK(SaveAnimationController(path, definition, error)); // フォルダも作る
	CHECK(GetAnimationControllerRevision(path) == before + 1);
	AnimationControllerDefinition loaded;
	CHECK(LoadAnimationController(path, loaded, error));
	CHECK(WriteAnimationController(loaded) == WriteAnimationController(definition));
	NotifyAnimationControllerChanged(path);
	CHECK(GetAnimationControllerRevision(path) == before + 2);
	CHECK(GetAnimationControllerRevision("Resource/Animation/Other.controller.json") == 0);
}

TEST_CASE(Animation_ControllerEditorEditsUndoesAndSaves) {
	ScopedControllerTempDirectory temp;
	std::filesystem::create_directories("Resource/Animation");
	AnimationControllerEditor editor;
	// 新しく作る（状態が 1つ。同じ名前があれば、番号を付ける）
	const std::string path = editor.CreateNew("Resource/Animation");
	CHECK(path == "Resource/Animation/NewController.controller.json");
	CHECK(editor.CreateNew("Resource/Animation") == "Resource/Animation/NewController2.controller.json");
	editor.Open(path);
	CHECK(editor.GetPath() == path);
	CHECK(editor.IsOpen());
	CHECK(!editor.HasUnsavedChanges());
	CHECK(editor.GetIssues().empty());
	CHECK(editor.GetDefinition().states.size() == 1);

	// 変えると、保存していない変更になり、元に戻せる
	AnimationStateDefinition wave;
	wave.name = "Wave";
	wave.loop = false;
	editor.GetDefinition().states.push_back(wave);
	CHECK(editor.HasUnsavedChanges());
	CHECK(editor.CanUndo());
	editor.CommitChanges();
	editor.GetDefinition().transitions.push_back({ kAnyState, "Wave", 0.2f, 1.0f, {} });
	editor.CommitChanges();
	editor.Undo();
	CHECK(editor.GetDefinition().transitions.empty());
	CHECK(editor.GetDefinition().states.size() == 2);
	editor.Undo();
	CHECK(editor.GetDefinition().states.size() == 1);
	CHECK(!editor.HasUnsavedChanges());
	editor.Redo();
	editor.Redo();
	CHECK(editor.GetDefinition().transitions.size() == 1);
	CHECK(!editor.CanRedo());

	// リセット: 最後に保存した状態に戻る（元に戻す操作の 1つなので、Ctrl+Z でリセットの前に戻せる）
	editor.Reset();
	CHECK(!editor.HasUnsavedChanges());
	CHECK(editor.GetDefinition().states.size() == 1);
	CHECK(editor.GetDefinition().transitions.empty());
	editor.Undo();
	CHECK(editor.GetDefinition().states.size() == 2);
	CHECK(editor.GetDefinition().transitions.size() == 1);
	CHECK(editor.HasUnsavedChanges());

	// まちがい（ない値の条件）があっても保存できる。ゲームでは読まない
	editor.GetDefinition().transitions[0].conditions.push_back({ "Missing", AnimationConditionOp::kIsSet, 0.0f });
	CHECK(!editor.GetIssues().empty());
	const uint64_t revision = GetAnimationControllerRevision(path);
	CHECK(editor.Save());
	CHECK(!editor.HasUnsavedChanges());
	CHECK(GetAnimationControllerRevision(path) == revision + 1); // 使っているモデルが読み直す
	AnimationControllerDefinition loaded;
	std::string error;
	CHECK(!LoadAnimationController(path, loaded, error));
	// 直して保存すると、読める
	AnimationParameter missing;
	missing.name = "Missing";
	editor.GetDefinition().parameters.push_back(missing);
	CHECK(editor.GetIssues().empty());
	CHECK(editor.Save());
	CHECK(LoadAnimationController(path, loaded, error));
	CHECK(loaded.states.size() == 2 && loaded.transitions.size() == 1);

	// 保存していない変更があるときに別のファイルを開くと、すぐには開かない（どうするか聞く）
	editor.GetDefinition().states[0].speed = 2.0f;
	editor.Open("Resource/Animation/NewController2.controller.json");
	CHECK(editor.GetPath() == path);
	CHECK(editor.HasUnsavedChanges());
	// 変更がなければ、すぐに開く
	editor.Undo();
	CHECK(!editor.HasUnsavedChanges());
	editor.Open("Resource/Animation/NewController2.controller.json");
	CHECK(editor.GetPath() == "Resource/Animation/NewController2.controller.json");
	// 読めないファイルは開かない（前のまま）
	editor.Open("Resource/Animation/NoSuchFile.controller.json");
	CHECK(editor.GetPath() == "Resource/Animation/NewController2.controller.json");
}

namespace {

// 揺れもののテスト用の骨: 根元（原点）→ 揺れる骨（高さ 1）→ 先（揺れる骨から X に 1。横向きの骨）
std::vector<GltfNode> MakeSpringNodes() {
	std::vector<GltfNode> nodes(3);
	nodes[0].name = "Root";
	nodes[0].children = { 1 };
	nodes[1].name = "Bone";
	nodes[1].parent = 0;
	nodes[1].translate = { 0.0f, 1.0f, 0.0f };
	nodes[1].children = { 2 };
	nodes[2].name = "Tip";
	nodes[2].parent = 1;
	nodes[2].translate = { 1.0f, 0.0f, 0.0f };
	for (GltfNode& node : nodes) {
		node.localMatrix = MakeAffineMatrixFromQuaternion(node.scale, node.rotate, node.translate);
	}
	nodes[0].worldMatrix = nodes[0].localMatrix;
	nodes[1].worldMatrix = Multiply(nodes[1].localMatrix, nodes[0].worldMatrix);
	nodes[2].worldMatrix = Multiply(nodes[2].localMatrix, nodes[1].worldMatrix);
	return nodes;
}

SpringBoneData MakeSpringData(float stiffness, float gravityPower, float drag) {
	SpringBoneData data;
	SpringChain chain;
	SpringJoint joint;
	joint.node = 1;
	joint.stiffness = stiffness;
	joint.gravityPower = gravityPower;
	joint.dragForce = drag;
	chain.joints.push_back(joint);
	chain.tailNode = 2;
	data.chains.push_back(chain);
	return data;
}

Vector3 TipOf(const Animator& animator) {
	return PositionOf(animator.GetNodeWorlds()[2]);
}

} // namespace

TEST_CASE(Animation_RotationFromMatrixRoundTrip) {
	const Quaternion samples[] = {
		IdentityQuaternion(),
		MakeRotateAxisAngleQuaternion({ 0.0f, 1.0f, 0.0f }, 2.5f),
		MakeRotateAxisAngleQuaternion(Normalize(Vector3{ 1.0f, 2.0f, -0.5f }), 1.1f),
		MakeRotateAxisAngleQuaternion({ 1.0f, 0.0f, 0.0f }, 3.1f),
		MakeRotateAxisAngleQuaternion({ 0.0f, 0.0f, 1.0f }, -3.0f),
	};
	for (const Quaternion& q : samples) {
		// 拡大があっても、回転だけを取り出す
		const Matrix4x4 m = MakeAffineMatrixFromQuaternion({ 2.0f, 2.0f, 2.0f }, q, { 1.0f, 2.0f, 3.0f });
		const Quaternion back = RotationFromMatrix(m);
		const Vector3 v = { 0.3f, -0.7f, 0.2f };
		const Vector3 a = RotateVector(v, q);
		const Vector3 b = RotateVector(v, back);
		CHECK_NEAR(a.x, b.x, 1e-4f);
		CHECK_NEAR(a.y, b.y, 1e-4f);
		CHECK_NEAR(a.z, b.z, 1e-4f);
	}
}

TEST_CASE(Animation_SpringBoneHangsWithGravityAndKeepsLength) {
	const std::vector<GltfNode> nodes = MakeSpringNodes();
	Animator animator;
	animator.Bind(nodes, {});
	SpringBoneSystem springs;
	springs.Setup(MakeSpringData(0.0f, 1.0f, 0.4f), animator);
	CHECK(springs.GetJointCount() == 1);
	const Matrix4x4 world = MakeIdentity4x4();
	for (int i = 0; i < 600; ++i) { // 10 秒
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, world, 1.0f / 60.0f);
		const Vector3 tip = TipOf(animator);
		CHECK_NEAR(Length(tip - Vector3{ 0.0f, 1.0f, 0.0f }), 1.0f, 1e-3f); // 骨の長さは変わらない
	}
	// 重力で、真下に垂れる
	const Vector3 tip = TipOf(animator);
	CHECK_NEAR(tip.x, 0.0f, 0.02f);
	CHECK_NEAR(tip.y, 0.0f, 0.02f);

	// 揺らさないと、アニメーションの姿勢（横向き）のまま
	springs.GetSettings().enabled = false;
	animator.Update(1.0f / 60.0f);
	springs.Update(animator, world, 1.0f / 60.0f);
	CHECK_NEAR(TipOf(animator).x, 1.0f, 1e-4f);
	CHECK_NEAR(TipOf(animator).y, 1.0f, 1e-4f);
}

TEST_CASE(Animation_SpringBoneSwaysWhenMovedAndReturns) {
	const std::vector<GltfNode> nodes = MakeSpringNodes();
	Animator animator;
	animator.Bind(nodes, {});
	SpringBoneSystem springs;
	springs.Setup(MakeSpringData(1.0f, 0.0f, 0.4f), animator);
	// 止まっているときは、元の向き
	for (int i = 0; i < 10; ++i) {
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, MakeIdentity4x4(), 1.0f / 60.0f);
	}
	CHECK_NEAR(TipOf(animator).y, 1.0f, 1e-4f);
	// モデルを上に動かすと、骨の先が遅れて、下に垂れる
	float lowest = 10.0f;
	for (int i = 0; i < 30; ++i) {
		const float height = static_cast<float>(i + 1) * 0.05f;
		const Matrix4x4 world = MakeAffineMatrix({ 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, height, 0.0f });
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, world, 1.0f / 60.0f);
		lowest = (std::min)(lowest, Transform(TipOf(animator), world).y - (1.0f + height));
	}
	CHECK(lowest < -0.05f);
	// 止めると、硬さで元の向きに戻る
	const Matrix4x4 still = MakeAffineMatrix({ 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.5f, 0.0f });
	for (int i = 0; i < 600; ++i) {
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, still, 1.0f / 60.0f);
	}
	CHECK_NEAR(TipOf(animator).x, 1.0f, 0.02f);
	CHECK_NEAR(TipOf(animator).y, 1.0f, 0.02f);

	// 揺れを戻すと、すぐに今の姿勢から
	springs.Reset();
	animator.Update(1.0f / 60.0f);
	springs.Update(animator, still, 1.0f / 60.0f);
	CHECK_NEAR(TipOf(animator).y, 1.0f, 1e-3f);
}

TEST_CASE(Animation_SpringBoneIsPushedOutOfCollider) {
	const std::vector<GltfNode> nodes = MakeSpringNodes();
	Animator animator;
	animator.Bind(nodes, {});
	SpringBoneData data = MakeSpringData(0.0f, 1.0f, 0.4f);
	data.chains[0].joints[0].hitRadius = 0.05f;
	// 垂れる先に、球を置く（根元に付ける。中心 (0, 0.2, 0)・半径 0.4）
	SpringCollider sphere;
	sphere.node = 0;
	sphere.offset = { 0.0f, 0.2f, 0.0f };
	sphere.radius = 0.4f;
	data.colliders.push_back(sphere);
	data.chains[0].colliders.push_back(0);
	SpringBoneSystem springs;
	springs.Setup(data, animator);
	CHECK(springs.GetColliderCount() == 1);
	for (int i = 0; i < 600; ++i) {
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, MakeIdentity4x4(), 1.0f / 60.0f);
		const Vector3 tip = TipOf(animator);
		CHECK(Length(tip - Vector3{ 0.0f, 0.2f, 0.0f }) >= 0.45f - 0.01f); // 球（+ 骨の先の半径）の中に入らない（長さを保つ分、わずかに入る）
		CHECK_NEAR(Length(tip - Vector3{ 0.0f, 1.0f, 0.0f }), 1.0f, 1e-3f);
	}
	// 球の横に、乗っている（真下までは行けない）
	CHECK(TipOf(animator).x > 0.1f);
	// カプセルでも同じ（縦の線分 (0,0)〜(0,0.4)）
	data.colliders[0].shape = SpringColliderShape::kCapsule;
	data.colliders[0].offset = { 0.0f, 0.0f, 0.0f };
	data.colliders[0].tail = { 0.0f, 0.4f, 0.0f };
	data.colliders[0].radius = 0.3f;
	springs.Setup(data, animator);
	for (int i = 0; i < 600; ++i) {
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, MakeIdentity4x4(), 1.0f / 60.0f);
	}
	const Vector3 tip = TipOf(animator);
	CHECK(std::sqrt(tip.x * tip.x + tip.z * tip.z) >= 0.35f - 0.01f);
}

TEST_CASE(Animation_LoopSeamIsBlended) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	// 最初（0 度）と最後（90 度）が違う: つなぎ目で、最後の姿勢から最初へ混ぜる
	animator.Play(MakeTurnClip(), true);
	animator.Update(0.95f);
	CHECK(!animator.IsFading());
	animator.Update(0.1f); // 1 周して 0.05 秒
	CHECK(animator.IsFading());
	CHECK_NEAR(animator.GetTime(), 0.05f, 1e-4f);
	Vector3 child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK(child.z < -0.8f); // まだ、ほとんど最後の姿勢（90 度。z = -1）
	for (int i = 0; i < 20; ++i) {
		animator.Update(1.0f / 60.0f);
	}
	CHECK(!animator.IsFading()); // 0.3 秒で混ぜ終わる
	CHECK_NEAR(animator.GetTime(), 0.05f + 20.0f / 60.0f, 1e-3f);

	// 混ぜない設定: すぐに最初の姿勢
	animator.SetLoopBlendTime(0.0f);
	animator.Play(MakeTurnClip(), true);
	animator.Update(0.95f);
	animator.Update(0.1f);
	CHECK(!animator.IsFading());
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK(child.z > -0.2f);

	// 最初と最後が同じアニメーション（くり返しの動き）は、混ぜない
	animator.SetLoopBlendTime(Animator::kDefaultLoopBlendTime);
	auto cycle = std::make_shared<AnimationClip>();
	cycle->channels.push_back(MakeChannel(AnimationPath::kRotation, AnimationInterpolation::kLinear,
		{ 0.0f, 0.5f, 1.0f }, { { 0.0f, 0.0f, 0.0f, 1.0f }, { 0.0f, kHalfSqrt2, 0.0f, kHalfSqrt2 }, { 0.0f, 0.0f, 0.0f, 1.0f } }));
	cycle->ComputeDuration();
	animator.Play(cycle, true);
	animator.Update(0.95f);
	animator.Update(0.1f);
	CHECK(!animator.IsFading());
}

TEST_CASE(Animation_SpringProfileClassifiesAndRoundTrips) {
	// VRoid の名前から、髪・胸・服に分ける
	CHECK(ClassifySpringChain("Hair") == SpringCategory::kHair);
	CHECK(ClassifySpringChain("J_Sec_Hair1_01") == SpringCategory::kHair);
	CHECK(ClassifySpringChain("Bust") == SpringCategory::kBust);
	CHECK(ClassifySpringChain("TopsUpperArm") == SpringCategory::kClothes);
	CHECK(ClassifySpringChain("Hood") == SpringCategory::kClothes);
	CHECK(SpringProfilePathFor("Resource/Model/Sora.vrm") == "Resource/Model/Sora.spring.json");
	CHECK(SpringProfilePathFor("Resource/Model.v2/Fox") == "Resource/Model.v2/Fox.spring.json");

	// 分類 × 名前ごとの倍率
	SpringBoneProfile profile;
	profile.categories[static_cast<size_t>(SpringCategory::kClothes)].gravity = 2.0f;
	profile.categories[static_cast<size_t>(SpringCategory::kBust)].enabled = false;
	profile.categoryOverrides["Hood"] = SpringCategory::kHair; // フードは髪として扱う
	SpringGroupSettings sleeve;
	sleeve.gravity = 0.5f;
	sleeve.hitRadius = 1.5f;
	profile.groups["Sleeve"] = sleeve;
	CHECK(profile.CategoryOf("Hood") == SpringCategory::kHair);
	CHECK(!profile.Resolve("Bust").enabled);
	CHECK_NEAR(profile.Resolve("Sleeve").gravity, 1.0f, 1e-6f); // 2 × 0.5
	CHECK_NEAR(profile.Resolve("Sleeve").hitRadius, 1.5f, 1e-6f);
	CHECK_NEAR(profile.Resolve("Hood").gravity, 1.0f, 1e-6f);    // 髪の倍率（1）

	// 書いて読むと、同じもの
	const std::string text = WriteSpringBoneProfile(profile);
	SpringBoneProfile again;
	std::string error;
	CHECK(ParseSpringBoneProfile(text, again, error));
	CHECK(WriteSpringBoneProfile(again) == text);
	CHECK(again.categoryOverrides.size() == 1 && again.groups.size() == 1);
	CHECK(text.find("0.30000") == std::string::npos);
	// 1 のまま・自動と同じ分類は、名前ごとには書かない
	SpringBoneProfile plain;
	plain.groups["Hair"] = SpringGroupSettings{};
	plain.categoryOverrides["Hair"] = SpringCategory::kHair;
	SpringBoneProfile plainAgain;
	CHECK(ParseSpringBoneProfile(WriteSpringBoneProfile(plain), plainAgain, error));
	CHECK(plainAgain.groups.empty());
	CHECK(plainAgain.categoryOverrides.empty());
	CHECK(!ParseSpringBoneProfile("{ broken", plainAgain, error));
}

TEST_CASE(Animation_SpringProfileFileAndEditingCopy) {
	ScopedControllerTempDirectory temp;
	const std::string model = "Resource/Model/Test.vrm";
	const std::string profilePath = SpringProfilePathFor(model);
	// ファイルがなければ、すべて 1
	CHECK(GetSpringBoneProfile(model).categories[0].IsDefault());

	SpringBoneProfile saved;
	saved.categories[static_cast<size_t>(SpringCategory::kHair)].stiffness = 0.5f;
	std::string error;
	const uint64_t revision = GetSpringBoneProfileRevision(profilePath);
	CHECK(SaveSpringBoneProfile(profilePath, saved, error));
	CHECK(GetSpringBoneProfileRevision(profilePath) == revision + 1);
	CHECK(std::filesystem::exists(profilePath));
	CHECK_NEAR(GetSpringBoneProfile(model).categories[0].stiffness, 0.5f, 1e-6f);

	// 編集中は、その内容（保存する前から揺れ方に出る）
	SpringBoneProfile editing = saved;
	editing.categories[0].stiffness = 3.0f;
	SetEditingSpringBoneProfile(model, editing);
	CHECK_NEAR(GetSpringBoneProfile(model).categories[0].stiffness, 3.0f, 1e-6f);
	ClearEditingSpringBoneProfile(model);
	CHECK_NEAR(GetSpringBoneProfile(model).categories[0].stiffness, 0.5f, 1e-6f);

	// 外で書き換えたら、知らせると読み直す
	{
		std::ofstream file(profilePath, std::ios::binary | std::ios::trunc);
		file << R"({"categories":{"hair":{"stiffness":2}}})";
	}
	NotifySpringBoneProfileChanged(profilePath);
	CHECK_NEAR(GetSpringBoneProfile(model).categories[0].stiffness, 2.0f, 1e-6f);

	// 編集のウィンドウ: 保存・リセット・保存していない変更
	SpringBoneEditor editor;
	editor.Open(model);
	CHECK(editor.GetProfilePath() == profilePath);
	CHECK(!editor.HasUnsavedChanges());
	editor.GetProfile().categories[static_cast<size_t>(SpringCategory::kBust)].enabled = false;
	CHECK(editor.HasUnsavedChanges());
	editor.ApplyEditing(); // 保存する前から、モデルに出る
	CHECK(!GetSpringBoneProfile(model).categories[static_cast<size_t>(SpringCategory::kBust)].enabled);
	editor.Reset();
	CHECK(!editor.HasUnsavedChanges());
	CHECK(GetSpringBoneProfile(model).categories[static_cast<size_t>(SpringCategory::kBust)].enabled);
	editor.GetProfile().categories[static_cast<size_t>(SpringCategory::kClothes)].drag = 2.0f;
	CHECK(editor.Save());
	CHECK(!editor.HasUnsavedChanges());
	SpringBoneProfile loaded;
	{
		std::ifstream file(profilePath, std::ios::binary);
		std::stringstream buffer;
		buffer << file.rdbuf();
		CHECK(ParseSpringBoneProfile(buffer.str(), loaded, error));
	}
	CHECK_NEAR(loaded.categories[static_cast<size_t>(SpringCategory::kClothes)].drag, 2.0f, 1e-6f);
	CHECK_NEAR(loaded.categories[0].stiffness, 2.0f, 1e-6f);
}

TEST_CASE(Animation_SpringBoneProfilePerChain) {
	// 2 本の横向きの骨（髪と胸）。重力で垂れる
	std::vector<GltfNode> nodes(5);
	nodes[0].children = { 1, 3 };
	for (int i : { 1, 3 }) {
		nodes[static_cast<size_t>(i)].parent = 0;
		nodes[static_cast<size_t>(i)].translate = { 0.0f, 1.0f, i == 1 ? 0.0f : 2.0f };
		nodes[static_cast<size_t>(i)].children = { i + 1 };
		nodes[static_cast<size_t>(i + 1)].parent = i;
		nodes[static_cast<size_t>(i + 1)].translate = { 1.0f, 0.0f, 0.0f };
	}
	for (GltfNode& node : nodes) {
		node.localMatrix = MakeAffineMatrixFromQuaternion(node.scale, node.rotate, node.translate);
	}
	SpringBoneData data;
	for (int i : { 1, 3 }) {
		SpringChain chain;
		chain.name = i == 1 ? "Hair" : "Bust";
		SpringJoint joint;
		joint.node = i;
		joint.stiffness = 0.0f;
		joint.gravityPower = 1.0f;
		joint.dragForce = 0.4f;
		chain.joints.push_back(joint);
		chain.tailNode = i + 1;
		data.chains.push_back(chain);
	}
	Animator animator;
	animator.Bind(nodes, {});
	SpringBoneSystem springs;
	springs.Setup(data, animator);
	CHECK(springs.GetGroups().size() == 2);
	if (springs.GetGroups().size() == 2) {
		CHECK(springs.GetGroups()[0].name == "Hair" && springs.GetGroups()[0].jointCount == 1);
	}
	// 胸は揺らさない・髪は重力 0（どちらも、横向きのまま）
	SpringBoneProfile profile;
	profile.categories[static_cast<size_t>(SpringCategory::kBust)].enabled = false;
	profile.categories[static_cast<size_t>(SpringCategory::kHair)].gravity = 0.0f;
	springs.SetProfile(profile);
	for (int i = 0; i < 300; ++i) {
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, MakeIdentity4x4(), 1.0f / 60.0f);
	}
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[2]).y, 1.0f, 1e-3f);
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[4]).y, 1.0f, 1e-4f);
	// 胸を揺らし、髪に重力を戻すと、両方垂れる
	springs.SetProfile(SpringBoneProfile{});
	for (int i = 0; i < 600; ++i) {
		animator.Update(1.0f / 60.0f);
		springs.Update(animator, MakeIdentity4x4(), 1.0f / 60.0f);
	}
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[2]).y, 0.0f, 0.03f);
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[4]).y, 0.0f, 0.03f);
}

TEST_CASE(AnimationSet_GuessHumanBonesFromUnrealAndMixamoNames) {
	// Unreal のマネキン（Quaternius の Universal Animation Library など）
	std::vector<GltfNode> nodes;
	for (const char* name : { "root", "pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "Head",
		"clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
		"thigh_l", "calf_l", "foot_l", "ball_l", "thigh_r", "calf_r", "foot_r", "ball_r", "thumb_01_l" }) {
		GltfNode node;
		node.name = name;
		nodes.push_back(node);
	}
	auto find = [](const std::vector<GltfHumanBone>& bones, const std::string& name) {
		for (const GltfHumanBone& bone : bones) {
			if (bone.name == name) {
				return bone.node;
			}
		}
		return -1;
	};
	const std::vector<GltfHumanBone> unreal = GuessHumanBones(nodes);
	CHECK(find(unreal, "hips") == 1);
	CHECK(find(unreal, "head") == 6);
	CHECK(find(unreal, "leftUpperArm") == 8);
	CHECK(find(unreal, "rightLowerLeg") == 20);
	CHECK(find(unreal, "leftToes") == 18);

	// Mixamo（"mixamorig:" が付いた名前）
	std::vector<GltfNode> mixamo;
	for (const char* name : { "mixamorig:Hips", "mixamorig:Spine", "mixamorig:Head", "mixamorig:LeftArm", "mixamorig:RightUpLeg", "mixamorig:LeftLeg",
		"mixamorig:Neck", "mixamorig:LeftForeArm", "mixamorig:RightArm", "mixamorig:RightLeg", "mixamorig:LeftUpLeg", "mixamorig:LeftFoot" }) {
		GltfNode node;
		node.name = name;
		mixamo.push_back(node);
	}
	const std::vector<GltfHumanBone> mixamoBones = GuessHumanBones(mixamo);
	CHECK(find(mixamoBones, "hips") == 0);
	CHECK(find(mixamoBones, "leftUpperArm") == 3);
	CHECK(find(mixamoBones, "rightUpperLeg") == 4);

	// 人型でない（腰がない）: 空
	std::vector<GltfNode> other(1);
	other[0].name = "Bone";
	CHECK(GuessHumanBones(other).empty());
}

TEST_CASE(Animation_BlendMixesByParameterAndSyncsPhase) {
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	// 0 度（1 秒）と 90 度（2 秒）を、値 0〜2 で混ぜる（並びが逆でも、threshold の順に直す）
	std::vector<Animator::BlendEntry> entries = { { MakeHoldClip("Ninety", 90.0f, 2.0f), 2.0f }, { MakeHoldClip("Zero", 0.0f, 1.0f), 0.0f } };
	animator.PlayBlend(entries, 1.0f, true);
	CHECK(animator.IsBlending());
	CHECK(animator.GetBlendEntries().size() == 2 && animator.GetBlendEntries()[0].threshold == 0.0f);
	Vector3 child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, kHalfSqrt2, 1e-3f); // ちょうど真ん中: 45 度
	CHECK_NEAR(child.z, -kHalfSqrt2, 1e-3f);

	// 混ぜる 2 つと割合、1 周の長さ
	size_t first = 9;
	size_t second = 9;
	float weight = -1.0f;
	Animator::FindBlendPair(animator.GetBlendEntries(), 0.5f, first, second, weight);
	CHECK(first == 0 && second == 1);
	CHECK_NEAR(weight, 0.25f, 1e-6f);
	Animator::FindBlendPair(animator.GetBlendEntries(), -1.0f, first, second, weight);
	CHECK(first == 0 && second == 0 && weight == 0.0f);
	Animator::FindBlendPair(animator.GetBlendEntries(), 5.0f, first, second, weight);
	CHECK(first == 1 && second == 1);
	CHECK_NEAR(animator.GetDuration(), 1.5f, 1e-6f);

	// 進み具合で進める（1.5 秒で 1 周）
	animator.Update(0.75f);
	CHECK_NEAR(animator.GetTime(), 0.75f, 1e-4f);
	animator.Update(0.75f);
	CHECK_NEAR(animator.GetTime(), 0.0f, 1e-3f);
	// 値を変えると、混ぜ方も変わる
	animator.SetBlendParameter(2.0f);
	animator.Update(0.0f);
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.z, -1.0f, 1e-3f);

	// 混ぜているところから、1 つのアニメーションへ、なめらかに切り替える
	animator.SetBlendParameter(1.0f);
	animator.Update(0.0f);
	animator.CrossFade(MakeHoldClip("Zero", 0.0f), 1.0f, true);
	CHECK(!animator.IsBlending());
	animator.Update(0.5f); // 45 度と 0 度の真ん中
	child = PositionOf(animator.GetNodeWorlds()[1]);
	CHECK_NEAR(child.x, std::cos(22.5f * 3.14159265f / 180.0f), 1e-3f);
	animator.Update(0.6f);
	CHECK(!animator.IsFading());
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[1]).x, 1.0f, 1e-3f);
}

TEST_CASE(Animation_ControllerBlendStateAndKeyValues) {
	const char* json = R"({
		"states": [
			{ "name": "Move", "blend": { "parameter": "Speed", "clips": [
				{ "clip": "Idle", "threshold": 0 }, { "file": "Resource/Animation/Run.glb", "clip": "Run", "threshold": 4 } ] } },
			{ "name": "Wave", "clip": "Wave" }
		],
		"parameters": [ { "name": "Speed", "type": "float", "value": 0 }, { "name": "Guard", "type": "bool" } ],
		"transitions": [],
		"keys": [ { "key": "1", "trigger": "Speed", "value": 1.5 }, { "key": "G", "trigger": "Guard" } ]
	})";
	AnimationControllerDefinition definition;
	std::string error;
	CHECK(ParseAnimationController(json, definition, error));
	CHECK(error.empty());
	CHECK(definition.states.size() == 2);
	if (definition.states.size() != 2) {
		return;
	}
	const AnimationStateDefinition& move = definition.states[0];
	CHECK(move.IsBlend());
	CHECK(move.blendParameter == "Speed");
	CHECK(move.blendClips.size() == 2);
	CHECK(move.blendClips.size() == 2 && move.blendClips[1].file == "Resource/Animation/Run.glb" && move.blendClips[1].threshold == 4.0f);
	CHECK(!definition.states[1].IsBlend());
	CHECK(definition.keys.size() == 2 && definition.keys[0].value == 1.5f);

	// 書いて、読み直しても同じ
	AnimationControllerDefinition again;
	CHECK(ParseAnimationController(WriteAnimationController(definition), again, error));
	CHECK(again.states.size() == 2 && again.states[0].blendClips.size() == 2 && again.states[0].blendParameter == "Speed");
	CHECK(again.keys.size() == 2 && again.keys[0].value == 1.5f);

	// まちがい: 混ぜる値がない・数でない
	AnimationControllerDefinition broken = definition;
	broken.states[0].blendParameter = "Guard";
	CHECK(!ValidateAnimationController(broken).empty());
	broken.states[0].blendParameter = "Nothing";
	CHECK(!ValidateAnimationController(broken).empty());

	// 動かす: 値 Speed で混ぜる（0 → Idle（0 度）、4 → Run（90 度））
	const std::vector<GltfNode> nodes = MakeTwoBones();
	Animator animator;
	animator.Bind(nodes, {});
	AnimationController controller;
	controller.Setup(definition, &animator, [](const std::string&, const std::string& clip) -> std::shared_ptr<const AnimationClip> {
		if (clip == "Idle") { return MakeHoldClip("Idle", 0.0f); }
		if (clip == "Run") { return MakeHoldClip("Run", 90.0f); }
		return MakeHoldClip("Other", 0.0f);
	});
	CHECK(controller.GetWarnings().empty());
	CHECK(animator.IsBlending());
	controller.Update(0.1f);
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[1]).x, 1.0f, 1e-3f);
	controller.SetFloat("Speed", 2.0f);
	controller.Update(0.1f);
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[1]).x, kHalfSqrt2, 1e-3f);
	controller.SetFloat("Speed", 4.0f);
	controller.Update(0.1f);
	CHECK_NEAR(PositionOf(animator.GetNodeWorlds()[1]).z, -1.0f, 1e-3f);
}

// ===== 表情のタイムライン =====

TEST_CASE(Expression_TrackEvaluatesWithInterpolation) {
	ExpressionTrack track;
	track.expression = "happy";
	track.keys = { { 1.0f, 1.0f, ExpressionInterpolation::kLinear }, { 0.0f, 0.0f, ExpressionInterpolation::kSmooth },
		{ 2.0f, 0.0f, ExpressionInterpolation::kStep }, { 3.0f, 0.5f, ExpressionInterpolation::kSmooth } };
	track.SortKeys();
	CHECK(track.keys[0].time == 0.0f && track.keys[3].time == 3.0f);
	CHECK_NEAR(track.Evaluate(-1.0f), 0.0f, 1e-6f);  // 最初のキーより前: 最初のキーのまま
	CHECK_NEAR(track.Evaluate(0.5f), 0.5f, 1e-6f);   // なめらか: 真ん中は半分
	CHECK_NEAR(track.Evaluate(0.25f), 0.15625f, 1e-6f); // なめらか: 始まりはゆっくり（0.25 → 0.156）
	CHECK_NEAR(track.Evaluate(1.25f), 0.75f, 1e-6f); // まっすぐ
	CHECK_NEAR(track.Evaluate(2.9f), 0.0f, 1e-6f);   // パッと: 次のキーまで、前のキーのまま
	CHECK_NEAR(track.Evaluate(3.0f), 0.5f, 1e-6f);
	CHECK_NEAR(track.Evaluate(10.0f), 0.5f, 1e-6f);  // 最後のキーより後: 最後のキーのまま
}

TEST_CASE(Expression_TimelineReadWriteAndKeys) {
	CHECK(ExpressionTimelinePathFor("Resource/Model/Sora.vrm") == "Resource/Model/Sora.face.json");
	CHECK(ExpressionAnimationKey("Resource/Animation/UAL.glb", "Wave") == "Resource/Animation/UAL.glb#Wave");
	CHECK(ExpressionAnimationKey("Resource/Animation/VRMA_01.vrma", "") == "Resource/Animation/VRMA_01.vrma");
	std::string file;
	std::string clip;
	SplitExpressionAnimationKey("Resource/Animation/UAL.glb#Wave", file, clip);
	CHECK(file == "Resource/Animation/UAL.glb" && clip == "Wave");
	SplitExpressionAnimationKey("#Idle", file, clip);
	CHECK(file.empty() && clip == "Idle");

	const char* json = R"({ "animations": {
		"Resource/Animation/UAL.glb#Wave": { "keys": [
			{ "time": 0.5, "expression": "happy", "weight": 1 },
			{ "time": 0, "expression": "happy", "weight": 0 },
			{ "time": 1.2, "expression": "blink", "weight": 2, "interp": "step" },
			{ "time": 1, "weight": 1 } ] },
		"#Idle": { "keys": [] } } })";
	ExpressionTimeline timeline;
	std::string error;
	CHECK(ParseExpressionTimeline(json, timeline, error));
	CHECK(timeline.animations.size() == 1); // キーのないものは読まない
	const ExpressionClip* wave = timeline.Find("Resource/Animation/UAL.glb#Wave");
	CHECK(wave != nullptr);
	if (wave == nullptr) {
		return;
	}
	CHECK(wave->tracks.size() == 2); // 名前のないキーは使わない
	const ExpressionTrack* happy = wave->FindTrack("happy");
	CHECK(happy != nullptr && happy->keys.size() == 2 && happy->keys[0].time == 0.0f); // 時間の順に並べ直す
	const ExpressionTrack* blink = wave->FindTrack("blink");
	CHECK(blink != nullptr && blink->keys[0].weight == 1.0f && blink->keys[0].interpolation == ExpressionInterpolation::kStep); // 強さは 0〜1
	CHECK(wave->DrivesBlink());
	CHECK(timeline.Find("#Idle") == nullptr);

	// 書いて、読み直しても同じ
	ExpressionTimeline again;
	CHECK(ParseExpressionTimeline(WriteExpressionTimeline(timeline), again, error));
	CHECK(WriteExpressionTimeline(again) == WriteExpressionTimeline(timeline));
	CHECK(again.Find("Resource/Animation/UAL.glb#Wave") != nullptr);

	// 壊れた JSON
	CHECK(!ParseExpressionTimeline("{ broken", again, error));
	CHECK(!error.empty());
}

TEST_CASE(Expression_FadeBetweenAnimations) {
	ExpressionClip wave;
	wave.GetOrAddTrack("happy").keys = { { 0.0f, 1.0f } };
	ExpressionClip idle;
	idle.GetOrAddTrack("sad").keys = { { 0.0f, 1.0f } };
	auto base = [](const std::string& name) { return name == "happy" ? 0.2f : 0.0f; }; // 詳細パネルの値（happy だけ 0.2）
	std::vector<std::pair<std::string, float>> out;
	auto valueOf = [&](const std::string& name) {
		for (const auto& [n, v] : out) {
			if (n == name) {
				return v;
			}
		}
		return -1.0f; // 入っていない
	};

	// 切り替えていない: 今のアニメーションのキーだけ
	EvaluateExpressionTimeline(&wave, 0.0f, nullptr, 0.0f, 1.0f, base, out);
	CHECK(out.size() == 1);
	CHECK_NEAR(valueOf("happy"), 1.0f, 1e-6f);
	CHECK(valueOf("sad") < 0.0f);

	// idle → wave に切り替えている途中（wave が 25%）: キーのない側は、詳細パネルの値と混ぜる
	EvaluateExpressionTimeline(&wave, 0.0f, &idle, 0.0f, 0.25f, base, out);
	CHECK(out.size() == 2);
	CHECK_NEAR(valueOf("happy"), 0.2f + (1.0f - 0.2f) * 0.25f, 1e-6f);
	CHECK_NEAR(valueOf("sad"), 1.0f - 0.25f, 1e-6f);

	// 表情を付けていないアニメーションへの切り替え: 付けていた表情が、だんだん詳細パネルの値に戻る
	EvaluateExpressionTimeline(nullptr, 0.0f, &wave, 0.0f, 0.5f, base, out);
	CHECK_NEAR(valueOf("happy"), 1.0f + (0.2f - 1.0f) * 0.5f, 1e-6f);
}

TEST_CASE(Expression_SaveRemovesFileWhenEmpty) {
	const std::filesystem::path dir = std::filesystem::temp_directory_path() / "cg2_face_test";
	std::filesystem::create_directories(dir);
	const std::string model = (dir / "Model.vrm").string();
	const std::string path = ExpressionTimelinePathFor(model);
	ExpressionTimeline timeline;
	timeline.animations["#Wave"].GetOrAddTrack("happy").keys.push_back({ 0.5f, 1.0f });
	std::string error;
	CHECK(SaveExpressionTimeline(path, timeline, error));
	CHECK(std::filesystem::exists(path));
	CHECK(GetExpressionTimeline(model).Find("#Wave") != nullptr);
	// 編集中の内容があれば、そちらを使う
	ExpressionTimeline editing;
	SetEditingExpressionTimeline(model, editing);
	CHECK(GetExpressionTimeline(model).Find("#Wave") == nullptr);
	ClearEditingExpressionTimeline(model);
	CHECK(GetExpressionTimeline(model).Find("#Wave") != nullptr);
	// キーが 1 つもなければ、ファイルを消す
	const uint64_t revision = GetExpressionTimelineRevision(path);
	CHECK(SaveExpressionTimeline(path, ExpressionTimeline{}, error));
	CHECK(!std::filesystem::exists(path));
	CHECK(GetExpressionTimelineRevision(path) == revision + 1);
	std::filesystem::remove_all(dir);
}
