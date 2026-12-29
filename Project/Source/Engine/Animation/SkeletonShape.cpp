#include "SkeletonShape.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Animation/Animator.h"
#include "Math/TransformMatrix.h"

namespace Engine {

namespace {

	Vector3 Sub(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	Vector3 Add(const Vector3& a, const Vector3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
	Vector3 Mul(const Vector3& a, float s) { return { a.x * s, a.y * s, a.z * s }; }
	float DotOf(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	Vector3 CrossOf(const Vector3& a, const Vector3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
	float LengthOf(const Vector3& v) { return std::sqrt(DotOf(v, v)); }
	Vector3 Unit(const Vector3& v, const Vector3& fallback) {
		const float length = LengthOf(v);
		return length > 1.0e-6f ? Mul(v, 1.0f / length) : fallback;
	}

} // namespace

void BuildBoneShapes(const Animator& animator, const Matrix4x4& objectWorld, const std::vector<GltfHumanBone>& humanBones, std::vector<BoneShape>& out) {
	out.clear();
	const std::vector<Matrix4x4>& locals = animator.GetNodeWorlds();
	const size_t count = locals.size();

	// ワールドの行列と位置
	std::vector<Matrix4x4> worlds(count);
	std::vector<Vector3> positions(count);
	for (size_t i = 0; i < count; ++i) {
		worlds[i] = Multiply(locals[i], objectWorld);
		positions[i] = { worlds[i].m[3][0], worlds[i].m[3][1], worlds[i].m[3][2] };
	}
	std::vector<uint8_t> isHuman(count, 0);
	for (const GltfHumanBone& bone : humanBones) {
		if (bone.node >= 0 && static_cast<size_t>(bone.node) < count) {
			isHuman[static_cast<size_t>(bone.node)] = 1;
		}
	}
	// 骨の、骨である子
	std::vector<std::vector<size_t>> children(count);
	for (size_t i = 0; i < count; ++i) {
		const int32_t parent = animator.GetParent(i);
		if (parent >= 0 && animator.IsJoint(i) && animator.IsJoint(static_cast<size_t>(parent))) {
			children[static_cast<size_t>(parent)].push_back(i);
		}
	}

	for (size_t i = 0; i < count; ++i) {
		if (!animator.IsJoint(i)) {
			continue;
		}
		const int32_t parent = animator.GetParent(i);
		const bool hasJointParent = parent >= 0 && animator.IsJoint(static_cast<size_t>(parent));
		// 親からの向き（親がなければ、上）
		const Vector3 incoming = hasJointParent ? Unit(Sub(positions[i], positions[static_cast<size_t>(parent)]), { 0.0f, 1.0f, 0.0f }) : Vector3{ 0.0f, 1.0f, 0.0f };

		// 先: 子のうち、骨の続きの向きに近いもの（人型の骨があれば、人型の骨から選ぶ）
		bool anyHumanChild = false;
		for (size_t child : children[i]) {
			anyHumanChild = anyHumanChild || isHuman[child] != 0;
		}
		int64_t best = -1;
		float bestScore = -2.0f;
		for (size_t child : children[i]) {
			if (anyHumanChild && isHuman[child] == 0) {
				continue;
			}
			const Vector3 offset = Sub(positions[child], positions[i]);
			if (LengthOf(offset) < 1.0e-5f) {
				continue;
			}
			const float score = DotOf(Unit(offset, incoming), incoming);
			if (score > bestScore) {
				bestScore = score;
				best = static_cast<int64_t>(child);
			}
		}

		BoneShape shape;
		shape.head = positions[i];
		if (best >= 0) {
			shape.tail = positions[static_cast<size_t>(best)];
		} else {
			// 子がない（指先・頭など）: 親からの向きに、親の骨の半分の長さだけ伸ばす
			const float parentLength = hasJointParent ? LengthOf(Sub(positions[i], positions[static_cast<size_t>(parent)])) : 0.1f;
			shape.tail = Add(positions[i], Mul(incoming, (std::max)(parentLength * 0.5f, 0.02f)));
		}
		const Vector3 direction = Sub(shape.tail, shape.head);
		shape.length = LengthOf(direction);
		if (shape.length < 1.0e-5f) {
			continue;
		}
		const Vector3 forward = Mul(direction, 1.0f / shape.length);

		// ひし形のねじれ: 骨の行列の X 軸を、骨の向きと直角にしたもの（だめなら Z 軸）
		Vector3 side = { worlds[i].m[0][0], worlds[i].m[0][1], worlds[i].m[0][2] };
		side = Sub(side, Mul(forward, DotOf(side, forward)));
		if (LengthOf(side) < 1.0e-4f) {
			side = { worlds[i].m[2][0], worlds[i].m[2][1], worlds[i].m[2][2] };
			side = Sub(side, Mul(forward, DotOf(side, forward)));
		}
		side = Unit(side, std::fabs(forward.y) < 0.9f ? Unit(CrossOf(forward, { 0.0f, 1.0f, 0.0f }), { 1.0f, 0.0f, 0.0f }) : Vector3{ 1.0f, 0.0f, 0.0f });
		const Vector3 other = Unit(CrossOf(forward, side), { 0.0f, 0.0f, 1.0f });
		const float radius = shape.length * kBoneWidestRatio;
		shape.axisX = Mul(side, radius);
		shape.axisZ = Mul(other, radius);
		out.push_back(shape);
	}
}

} // namespace Engine
