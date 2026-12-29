#include "AnimationSet.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <unordered_map>

#include "Math/TransformMatrix.h"

namespace Engine {

namespace {

	// クォータニオンの積（a のあとに b ではなく、「b を回してから a で回す」= 行列の a・b。glTF と同じ決まり）
	// このエンジンの行列（行ベクトルに掛ける形）では、子のワールドの回転 = 親のワールドの回転 * 子のローカルの回転 になる
	Quaternion Mul(const Quaternion& a, const Quaternion& b) {
		return {
			a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
			a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
			a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
			a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
		};
	}

	Quaternion Inv(const Quaternion& q) {
		return { -q.x, -q.y, -q.z, q.w }; // 長さ 1 のときは、共役が逆
	}

	// 行列（行ベクトルに掛ける形）の回転の部分から、クォータニオンを作る（行列で書かれたノード用）
	Quaternion RotationOf(const Matrix4x4& m) {
		// 各行の長さ（大きさ）で割って、回転だけにする
		float r[3][3];
		for (int row = 0; row < 3; ++row) {
			const float length = std::sqrt(m.m[row][0] * m.m[row][0] + m.m[row][1] * m.m[row][1] + m.m[row][2] * m.m[row][2]);
			for (int column = 0; column < 3; ++column) {
				r[row][column] = length > 1.0e-8f ? m.m[row][column] / length : 0.0f;
			}
		}
		// 行ベクトルの行列は、列ベクトルの回転行列の転置（R[i][j] = r[j][i]）
		const float trace = r[0][0] + r[1][1] + r[2][2];
		Quaternion q;
		if (trace > 0.0f) {
			const float s = std::sqrt(trace + 1.0f) * 2.0f;
			q = { (r[1][2] - r[2][1]) / s, (r[2][0] - r[0][2]) / s, (r[0][1] - r[1][0]) / s, 0.25f * s };
		} else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
			const float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2.0f;
			q = { 0.25f * s, (r[1][0] + r[0][1]) / s, (r[2][0] + r[0][2]) / s, (r[1][2] - r[2][1]) / s };
		} else if (r[1][1] > r[2][2]) {
			const float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2.0f;
			q = { (r[1][0] + r[0][1]) / s, 0.25f * s, (r[2][1] + r[1][2]) / s, (r[2][0] - r[0][2]) / s };
		} else {
			const float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2.0f;
			q = { (r[2][0] + r[0][2]) / s, (r[2][1] + r[1][2]) / s, 0.25f * s, (r[0][1] - r[1][0]) / s };
		}
		return Normalize(q);
	}

	Quaternion LocalRotationOf(const GltfNode& node) {
		return node.hasMatrix ? RotationOf(node.localMatrix) : node.rotate;
	}

	// 読み込んだときの姿勢での、ノードごとのワールドの回転
	std::vector<Quaternion> RestWorldRotations(const std::vector<GltfNode>& nodes) {
		std::vector<Quaternion> result(nodes.size());
		std::vector<uint8_t> done(nodes.size(), 0);
		// 親を先に求める（深さの分だけ、たどる）
		for (size_t i = 0; i < nodes.size(); ++i) {
			std::vector<size_t> chain;
			for (int32_t n = static_cast<int32_t>(i); n >= 0 && done[static_cast<size_t>(n)] == 0; n = nodes[static_cast<size_t>(n)].parent) {
				chain.push_back(static_cast<size_t>(n));
				if (chain.size() > nodes.size()) {
					break; // 輪（読み込みで弾いているが、念のため）
				}
			}
			for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
				const GltfNode& node = nodes[*it];
				const Quaternion local = LocalRotationOf(node);
				result[*it] = (node.parent >= 0 && static_cast<size_t>(node.parent) < nodes.size())
					? Normalize(Mul(result[static_cast<size_t>(node.parent)], local))
					: local;
				done[*it] = 1;
			}
		}
		return result;
	}

	Vector4 ToVector4(const Quaternion& q) { return { q.x, q.y, q.z, q.w }; }

	int32_t FindHumanBone(const std::vector<GltfHumanBone>& bones, const std::string& name) {
		for (const GltfHumanBone& bone : bones) {
			if (bone.name == name) {
				return bone.node;
			}
		}
		return -1;
	}

	Matrix4x4 ParentWorldOf(const std::vector<GltfNode>& nodes, int32_t node) {
		const int32_t parent = nodes[static_cast<size_t>(node)].parent;
		return (parent >= 0 && static_cast<size_t>(parent) < nodes.size()) ? nodes[static_cast<size_t>(parent)].worldMatrix : MakeIdentity4x4();
	}

	// 骨の名前を、比べやすい形にする（小文字・":" より前を外す・"_" と "." と " " を外す）
	std::string NormalizeBoneName(const std::string& name) {
		std::string base = name;
		if (const size_t colon = base.find_last_of(':'); colon != std::string::npos) {
			base = base.substr(colon + 1); // "mixamorig:Hips" → "Hips"
		}
		std::string out;
		for (char c : base) {
			if (c == '_' || c == '.' || c == ' ') {
				continue;
			}
			out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
		}
		return out;
	}

	// よくある骨格の骨の名前（比べやすい形）→ VRM の人型の骨の名前
	// Unreal のマネキン（Quaternius の Universal Animation Library など）と Mixamo
	const std::unordered_map<std::string, std::string>& KnownBoneNames() {
		static const std::unordered_map<std::string, std::string> names = [] {
			std::unordered_map<std::string, std::string> map = {
				// Unreal のマネキン
				{ "pelvis", "hips" }, { "spine01", "spine" }, { "spine02", "chest" }, { "spine03", "upperChest" },
				{ "neck01", "neck" }, { "head", "head" },
				// Mixamo
				{ "hips", "hips" }, { "spine", "spine" }, { "spine1", "chest" }, { "spine2", "upperChest" }, { "neck", "neck" },
			};
			for (const char* side : { "l", "r" }) {
				const std::string vrm = std::string(side) == "l" ? "left" : "right";
				const std::string mixamo = std::string(side) == "l" ? "left" : "right";
				// Unreal のマネキン（"_l" / "_r" が後ろ）
				map[std::string("clavicle") + side] = vrm + "Shoulder";
				map[std::string("upperarm") + side] = vrm + "UpperArm";
				map[std::string("lowerarm") + side] = vrm + "LowerArm";
				map[std::string("hand") + side] = vrm + "Hand";
				map[std::string("thigh") + side] = vrm + "UpperLeg";
				map[std::string("calf") + side] = vrm + "LowerLeg";
				map[std::string("foot") + side] = vrm + "Foot";
				map[std::string("ball") + side] = vrm + "Toes";
				map[std::string("thumb01") + side] = vrm + "ThumbMetacarpal";
				map[std::string("thumb02") + side] = vrm + "ThumbProximal";
				map[std::string("thumb03") + side] = vrm + "ThumbDistal";
				const std::pair<const char*, const char*> fingers[] = { { "index", "Index" }, { "middle", "Middle" }, { "ring", "Ring" }, { "pinky", "Little" } };
				for (const auto& [ue, name] : fingers) {
					map[std::string(ue) + "01" + side] = vrm + name + "Proximal";
					map[std::string(ue) + "02" + side] = vrm + name + "Intermediate";
					map[std::string(ue) + "03" + side] = vrm + name + "Distal";
				}
				// Mixamo（"Left" / "Right" が前）
				const std::string m = mixamo;
				map[m + "shoulder"] = vrm + "Shoulder";
				map[m + "arm"] = vrm + "UpperArm";
				map[m + "forearm"] = vrm + "LowerArm";
				map[m + "hand"] = vrm + "Hand";
				map[m + "upleg"] = vrm + "UpperLeg";
				map[m + "leg"] = vrm + "LowerLeg";
				map[m + "foot"] = vrm + "Foot";
				map[m + "toebase"] = vrm + "Toes";
				map[m + "handthumb1"] = vrm + "ThumbMetacarpal";
				map[m + "handthumb2"] = vrm + "ThumbProximal";
				map[m + "handthumb3"] = vrm + "ThumbDistal";
				const std::pair<const char*, const char*> mixamoFingers[] = { { "index", "Index" }, { "middle", "Middle" }, { "ring", "Ring" }, { "pinky", "Little" } };
				for (const auto& [mx, name] : mixamoFingers) {
					map[m + "hand" + mx + "1"] = vrm + name + "Proximal";
					map[m + "hand" + mx + "2"] = vrm + name + "Intermediate";
					map[m + "hand" + mx + "3"] = vrm + name + "Distal";
				}
			}
			return map;
		}();
		return names;
	}

} // namespace

std::vector<GltfHumanBone> GuessHumanBones(const std::vector<GltfNode>& nodes) {
	std::vector<GltfHumanBone> bones;
	const auto& known = KnownBoneNames();
	for (size_t i = 0; i < nodes.size(); ++i) {
		const auto found = known.find(NormalizeBoneName(nodes[i].name));
		if (found == known.end()) {
			continue;
		}
		const bool duplicate = std::any_of(bones.begin(), bones.end(), [&](const GltfHumanBone& bone) { return bone.name == found->second; });
		if (!duplicate) {
			bones.push_back({ found->second, static_cast<int32_t>(i) });
		}
	}
	// 腰がなければ、人型として扱わない（名前で合わせる）
	const bool hasHips = std::any_of(bones.begin(), bones.end(), [](const GltfHumanBone& bone) { return bone.name == "hips"; });
	return hasHips && bones.size() >= 10 ? bones : std::vector<GltfHumanBone>{};
}

void MakeAnimationSet(GltfModelData&& data, const std::string& path, AnimationSet& out) {
	out = AnimationSet{};
	out.path = path;
	out.nodes = std::move(data.nodes);
	out.humanBones = std::move(data.humanBones);
	if (out.humanBones.empty()) {
		out.humanBones = GuessHumanBones(out.nodes); // VRMA でなくても、よくある骨格（Unreal のマネキン・Mixamo）なら人型として合わせる
	}
	for (AnimationClip& clip : data.animations) {
		out.clips.push_back(std::make_shared<const AnimationClip>(std::move(clip)));
	}
}

bool LoadAnimationSet(const std::string& path, AnimationSet& out, std::string& error) {
	GltfModelData data;
	if (!LoadGltfFile(path, data, error)) {
		return false;
	}
	MakeAnimationSet(std::move(data), path, out);
	if (out.clips.empty()) {
		error = "アニメーションが入っていません";
		return false;
	}
	return true;
}

std::shared_ptr<AnimationClip> RetargetAnimation(
	const AnimationSet& source,
	const AnimationClip& clip,
	const std::vector<GltfNode>& targetNodes,
	const std::vector<GltfHumanBone>& targetBones) {
	auto result = std::make_shared<AnimationClip>();
	result->name = clip.name;
	const int32_t sourceCount = static_cast<int32_t>(source.nodes.size());
	const int32_t targetCount = static_cast<int32_t>(targetNodes.size());

	// ---- 人型の骨の対応がないとき: ノードの名前で対応させ、値はそのまま ----
	if (source.humanBones.empty() || targetBones.empty()) {
		std::unordered_map<std::string, int32_t> targetByName;
		for (int32_t i = 0; i < targetCount; ++i) {
			targetByName.emplace(targetNodes[static_cast<size_t>(i)].name, i); // 同じ名前があれば、最初のもの
		}
		for (const AnimationChannel& channel : clip.channels) {
			if (channel.node < 0 || channel.node >= sourceCount) {
				continue;
			}
			const auto found = targetByName.find(source.nodes[static_cast<size_t>(channel.node)].name);
			if (found == targetByName.end()) {
				continue;
			}
			AnimationChannel copy = channel;
			copy.node = found->second;
			result->channels.push_back(std::move(copy));
		}
		result->ComputeDuration();
		return result;
	}

	// ---- 人型の骨: 名前で対応させ、読み込んだときの姿勢の違いを直す ----
	const std::vector<Quaternion> sourceWorld = RestWorldRotations(source.nodes);
	const std::vector<Quaternion> targetWorld = RestWorldRotations(targetNodes);

	// アニメーションのノード → 骨の名前
	std::unordered_map<int32_t, std::string> boneOfSource;
	for (const GltfHumanBone& bone : source.humanBones) {
		boneOfSource.emplace(bone.node, bone.name);
	}

	// 腰の高さの比（腰の移動の大きさを合わせる）
	const int32_t sourceHips = FindHumanBone(source.humanBones, "hips");
	const int32_t targetHips = FindHumanBone(targetBones, "hips");
	float hipsScale = 1.0f;
	if (sourceHips >= 0 && sourceHips < sourceCount && targetHips >= 0 && targetHips < targetCount) {
		const float sourceHeight = source.nodes[static_cast<size_t>(sourceHips)].worldMatrix.m[3][1];
		const float targetHeight = targetNodes[static_cast<size_t>(targetHips)].worldMatrix.m[3][1];
		if (std::fabs(sourceHeight) > 1.0e-4f) {
			hipsScale = targetHeight / sourceHeight;
		}
	}

	for (const AnimationChannel& channel : clip.channels) {
		const auto bone = boneOfSource.find(channel.node);
		if (bone == boneOfSource.end() || channel.node < 0 || channel.node >= sourceCount) {
			continue;
		}
		const int32_t target = FindHumanBone(targetBones, bone->second);
		if (target < 0 || target >= targetCount) {
			continue; // モデルにない骨（指・目など）
		}
		const size_t s = static_cast<size_t>(channel.node);
		const size_t t = static_cast<size_t>(target);

		AnimationChannel out = channel;
		out.node = target;
		if (channel.path == AnimationPath::kRotation) {
			// 回転: P' = L' * W'^-1 * (W * L^-1 * P * W^-1) * W'
			//   L・W: アニメーションの骨の、ローカル・ワールドの回転（読み込んだときの姿勢）
			//   L'・W': モデルの骨の、ローカル・ワールドの回転
			//   かっこの中が、ワールドの向きでの「読み込んだときの姿勢からの回転」
			const Quaternion sourceLocal = LocalRotationOf(source.nodes[s]);
			const Quaternion targetLocal = LocalRotationOf(targetNodes[t]);
			const Quaternion before = Mul(Mul(targetLocal, Inv(targetWorld[t])), Mul(sourceWorld[s], Inv(sourceLocal)));
			const Quaternion after = Mul(Inv(sourceWorld[s]), targetWorld[t]);
			for (Vector4& value : out.values) {
				const Quaternion q = Mul(Mul(before, ToQuaternion(value)), after);
				value = ToVector4(q); // スプラインの向きにも、同じ（線形の）変換をかけてよい
			}
		} else if (channel.path == AnimationPath::kTranslation) {
			if (channel.node != sourceHips) {
				continue; // 人型のアニメーションで動かす位置は、腰だけ
			}
			// 位置: アニメーションの親の座標 → ワールド → 腰の高さの比 → モデルの親の座標
			const Matrix4x4 sourceParent = ParentWorldOf(source.nodes, channel.node);
			const Matrix4x4 targetParentInverse = Inverse(ParentWorldOf(targetNodes, target));
			const bool cubic = channel.interpolation == AnimationInterpolation::kCubicSpline;
			for (size_t v = 0; v < out.values.size(); ++v) {
				const Vector3 local = ToVector3(out.values[v]);
				const bool isTangent = cubic && (v % 3) != 1; // スプラインの向きは、平行移動しない
				Vector3 world = isTangent ? TransformNormal(local, sourceParent) : Transform(local, sourceParent);
				world = { world.x * hipsScale, world.y * hipsScale, world.z * hipsScale };
				const Vector3 moved = isTangent ? TransformNormal(world, targetParentInverse) : Transform(world, targetParentInverse);
				out.values[v] = { moved.x, moved.y, moved.z, 0.0f };
			}
		} else {
			continue; // 大きさは、人型のアニメーションでは使わない
		}
		result->channels.push_back(std::move(out));
	}
	result->ComputeDuration();
	return result;
}

} // namespace Engine
