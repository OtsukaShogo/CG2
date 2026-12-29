#include "SpringBone.h"

#include <algorithm>
#include <cmath>

#include "Animation/Animator.h"
#include "Math/TransformMatrix.h"

namespace Engine {

namespace {

	// 行列の平行移動の部分（行ベクトルの形なので、4 行目）
	Vector3 TranslationOf(const Matrix4x4& m) {
		return { m.m[3][0], m.m[3][1], m.m[3][2] };
	}

	// 行列の拡大（X 軸の長さ。揺れものの骨は、同じ倍率で拡大する前提）
	float ScaleOf(const Matrix4x4& m) {
		return Length(Vector3{ m.m[0][0], m.m[0][1], m.m[0][2] });
	}

	// 線分 a-b の上で、p にいちばん近い点
	Vector3 ClosestPointOnSegment(const Vector3& a, const Vector3& b, const Vector3& p) {
		const Vector3 ab = b - a;
		const float lengthSquared = LengthSquared(ab);
		if (lengthSquared < 1e-12f) {
			return a;
		}
		const float t = std::clamp(Dot(p - a, ab) / lengthSquared, 0.0f, 1.0f);
		return a + ab * t;
	}

} // namespace

Quaternion RotationFromMatrix(const Matrix4x4& matrix) {
	// 拡大を取り除いた、各軸（行）
	float r[3][3];
	for (int row = 0; row < 3; ++row) {
		const float length = Length(Vector3{ matrix.m[row][0], matrix.m[row][1], matrix.m[row][2] });
		const float inverse = length > 1e-8f ? 1.0f / length : 0.0f;
		for (int column = 0; column < 3; ++column) {
			r[row][column] = matrix.m[row][column] * inverse;
		}
	}
	// MakeRotateMatrix の並び（行ベクトルの形。ふつうの回転行列の転置）から戻す
	Quaternion q;
	const float trace = r[0][0] + r[1][1] + r[2][2];
	if (trace > 0.0f) {
		const float s = std::sqrt(trace + 1.0f) * 2.0f;
		q.w = 0.25f * s;
		q.x = (r[1][2] - r[2][1]) / s;
		q.y = (r[2][0] - r[0][2]) / s;
		q.z = (r[0][1] - r[1][0]) / s;
	} else if (r[0][0] > r[1][1] && r[0][0] > r[2][2]) {
		const float s = std::sqrt(1.0f + r[0][0] - r[1][1] - r[2][2]) * 2.0f;
		q.w = (r[1][2] - r[2][1]) / s;
		q.x = 0.25f * s;
		q.y = (r[1][0] + r[0][1]) / s;
		q.z = (r[2][0] + r[0][2]) / s;
	} else if (r[1][1] > r[2][2]) {
		const float s = std::sqrt(1.0f + r[1][1] - r[0][0] - r[2][2]) * 2.0f;
		q.w = (r[2][0] - r[0][2]) / s;
		q.x = (r[1][0] + r[0][1]) / s;
		q.y = 0.25f * s;
		q.z = (r[2][1] + r[1][2]) / s;
	} else {
		const float s = std::sqrt(1.0f + r[2][2] - r[0][0] - r[1][1]) * 2.0f;
		q.w = (r[0][1] - r[1][0]) / s;
		q.x = (r[2][0] + r[0][2]) / s;
		q.y = (r[2][1] + r[1][2]) / s;
		q.z = 0.25f * s;
	}
	return Normalize(q);
}

void SpringBoneSystem::Setup(const SpringBoneData& data, const Animator& animator) {
	joints_.clear();
	colliders_.clear();
	chainColliders_.clear();
	chainNames_.clear();
	chainSettings_.clear();
	chainNeedsReset_.clear();
	groups_.clear();
	accumulator_ = 0.0f;
	needsReset_ = true;

	const size_t nodeCount = animator.GetNodeCount();
	auto validNode = [&](int32_t node) { return node >= 0 && static_cast<size_t>(node) < nodeCount; };

	for (const SpringCollider& collider : data.colliders) {
		colliders_.push_back(collider);
	}
	for (size_t c = 0; c < data.chains.size(); ++c) {
		const SpringChain& chain = data.chains[c];
		std::vector<int32_t> colliders;
		for (int32_t index : chain.colliders) {
			if (index >= 0 && static_cast<size_t>(index) < colliders_.size() && validNode(colliders_[static_cast<size_t>(index)].node)) {
				colliders.push_back(index);
			}
		}
		const size_t chainIndex = chainColliders_.size();
		chainColliders_.push_back(std::move(colliders));
		chainNames_.push_back(chain.name);
		chainSettings_.emplace_back();
		chainNeedsReset_.push_back(0);
		const size_t jointsBefore = joints_.size();

		for (size_t j = 0; j < chain.joints.size(); ++j) {
			const SpringJoint& params = chain.joints[j];
			if (!validNode(params.node) || animator.HasMatrix(static_cast<size_t>(params.node))) {
				continue;
			}
			Joint joint;
			joint.node = params.node;
			joint.parent = animator.GetParent(static_cast<size_t>(params.node));
			joint.initialRotation = animator.GetRestRotation(static_cast<size_t>(params.node));
			joint.params = params;
			joint.chain = chainIndex;
			joint.center = validNode(chain.center) ? chain.center : -1;

			// 骨の先: 次の骨（最後なら tailNode）の、この骨から見た位置
			const int32_t next = j + 1 < chain.joints.size() ? chain.joints[j + 1].node : chain.tailNode;
			if (validNode(next) && animator.GetParent(static_cast<size_t>(next)) == params.node) {
				joint.tailLocal = animator.GetRestTranslation(static_cast<size_t>(next));
			} else if (validNode(next)) {
				// 直接の子ではない: 読み込んだときの姿勢で、この骨から見た位置を求める
				const Matrix4x4 inverse = Inverse(animator.GetNodeWorlds()[static_cast<size_t>(params.node)]);
				joint.tailLocal = Transform(TranslationOf(animator.GetNodeWorlds()[static_cast<size_t>(next)]), inverse);
			} else if (LengthSquared(chain.tailOffset) > 1e-12f && j + 1 == chain.joints.size()) {
				joint.tailLocal = chain.tailOffset;
			} else {
				// 先の骨がない: 親からこの骨への向きに、7cm 先（ローカル空間に直す）
				const Matrix4x4& world = animator.GetNodeWorlds()[static_cast<size_t>(params.node)];
				const Vector3 position = TranslationOf(world);
				const Vector3 parentPosition = joint.parent >= 0 ? TranslationOf(animator.GetNodeWorlds()[static_cast<size_t>(joint.parent)]) : position - Vector3{ 0.0f, 1.0f, 0.0f };
				Vector3 direction = position - parentPosition;
				direction = LengthSquared(direction) > 1e-12f ? Normalize(direction) : Vector3{ 0.0f, -1.0f, 0.0f };
				const Vector3 tailWorld = position + direction * kVirtualTailLength;
				joint.tailLocal = Transform(tailWorld, Inverse(world));
			}
			if (LengthSquared(joint.tailLocal) < 1e-12f) {
				continue; // 骨の先が、根元と同じ（向きが決まらない）
			}
			joints_.push_back(joint);
		}

		// VRM の名前ごとのまとまり
		const size_t added = joints_.size() - jointsBefore;
		auto group = std::find_if(groups_.begin(), groups_.end(), [&](const Group& g) { return g.name == chain.name; });
		if (group == groups_.end()) {
			groups_.push_back({ chain.name, 0, 0 });
			group = groups_.end() - 1;
		}
		++group->chainCount;
		group->jointCount += added;
	}
}

void SpringBoneSystem::SetProfile(const SpringBoneProfile& profile) {
	for (size_t c = 0; c < chainNames_.size(); ++c) {
		const SpringGroupSettings settings = profile.Resolve(chainNames_[c]);
		if (settings.enabled && !chainSettings_[c].enabled) {
			chainNeedsReset_[c] = 1; // 揺らさないでいる間に姿勢が変わったので、今の姿勢から始める
		}
		chainSettings_[c] = settings;
	}
}

Matrix4x4 SpringBoneSystem::SceneWorld(const Animator& animator, int32_t node, const Matrix4x4& objectWorld) {
	if (node < 0) {
		return objectWorld;
	}
	return Multiply(animator.GetNodeWorlds()[static_cast<size_t>(node)], objectWorld);
}

void SpringBoneSystem::ResetTails(const Animator& animator, const Matrix4x4& objectWorld) {
	for (Joint& joint : joints_) {
		const Matrix4x4 world = SceneWorld(animator, joint.node, objectWorld);
		Vector3 tail = Transform(joint.tailLocal, world);
		if (joint.center >= 0) {
			tail = Transform(tail, Inverse(SceneWorld(animator, joint.center, objectWorld)));
		}
		joint.currentTail = tail;
		joint.previousTail = tail;
	}
	accumulator_ = 0.0f;
	needsReset_ = false;
}

void SpringBoneSystem::Update(Animator& animator, const Matrix4x4& objectWorld, float deltaTime) {
	if (joints_.empty() || !settings_.enabled) {
		needsReset_ = true; // 揺らしていない間に姿勢が変わるので、また揺らすときは最初から
		return;
	}
	if (needsReset_ || deltaTime > kResetDeltaTime) {
		ResetTails(animator, objectWorld);
	}
	// 揺らすようにしたばかりの列は、今の姿勢から
	for (Joint& joint : joints_) {
		if (chainNeedsReset_[joint.chain] != 0) {
			const Matrix4x4 world = SceneWorld(animator, joint.node, objectWorld);
			Vector3 tail = Transform(joint.tailLocal, world);
			if (joint.center >= 0) {
				tail = Transform(tail, Inverse(SceneWorld(animator, joint.center, objectWorld)));
			}
			joint.currentTail = tail;
			joint.previousTail = tail;
		}
	}
	std::fill(chainNeedsReset_.begin(), chainNeedsReset_.end(), static_cast<uint8_t>(0));
	accumulator_ += (std::max)(deltaTime, 0.0f);
	int steps = 0;
	while (accumulator_ >= kStepTime && steps < kMaxStepsPerUpdate) {
		accumulator_ -= kStepTime;
		Step(animator, objectWorld, kStepTime, true);
		++steps;
	}
	if (steps == kMaxStepsPerUpdate) {
		accumulator_ = 0.0f; // 追いつけない分は捨てる
	}
	if (steps == 0) {
		// このフレームは計算しない: アニメーションの姿勢に戻った骨を、今の先の位置へ向け直す
		Step(animator, objectWorld, 0.0f, false);
	}
}

void SpringBoneSystem::Step(Animator& animator, const Matrix4x4& objectWorld, float deltaTime, bool simulate) {
	const float stiffnessScale = (std::max)(settings_.stiffnessScale, 0.0f);
	const float gravityScale = settings_.gravityScale;
	const float dragScale = (std::max)(settings_.dragScale, 0.0f);

	for (Joint& joint : joints_) {
		const SpringGroupSettings& chain = chainSettings_[joint.chain];
		if (!chain.enabled) {
			continue; // 揺らさない列: アニメーションの姿勢のまま
		}
		const Matrix4x4 world = SceneWorld(animator, joint.node, objectWorld);
		const Vector3 position = TranslationOf(world);
		const Quaternion parentRotation = RotationFromMatrix(SceneWorld(animator, joint.parent, objectWorld));
		const Quaternion restRotation = Multiply(parentRotation, joint.initialRotation); // 硬さで戻る向き（ワールド）
		const float scale = ScaleOf(world);
		const float length = Length(joint.tailLocal) * scale;
		const Vector3 boneAxis = Normalize(RotateVector(joint.tailLocal, restRotation)); // 戻る向きの、骨の向き

		// center の空間とワールドとの行き来
		const bool hasCenter = joint.center >= 0;
		const Matrix4x4 centerWorld = hasCenter ? SceneWorld(animator, joint.center, objectWorld) : MakeIdentity4x4();
		const Matrix4x4 centerInverse = hasCenter ? Inverse(centerWorld) : MakeIdentity4x4();
		Vector3 current = hasCenter ? Transform(joint.currentTail, centerWorld) : joint.currentTail;

		if (simulate) {
			const Vector3 previous = hasCenter ? Transform(joint.previousTail, centerWorld) : joint.previousTail;
			const float drag = std::clamp(joint.params.dragForce * dragScale * (std::max)(chain.drag, 0.0f), 0.0f, 1.0f);
			Vector3 next = current
				+ (current - previous) * (1.0f - drag)                                                             // 慣性
				+ boneAxis * (joint.params.stiffness * stiffnessScale * (std::max)(chain.stiffness, 0.0f) * deltaTime) // 元の向きに戻る力
				+ joint.params.gravityDir * (joint.params.gravityPower * gravityScale * chain.gravity * deltaTime);    // 重力
			// 骨の長さを保つ
			Vector3 direction = next - position;
			direction = LengthSquared(direction) > 1e-12f ? Normalize(direction) : boneAxis;
			next = position + direction * length;
			// 当たり判定の外に押し出す
			Collide(animator, objectWorld, joint, position, length, scale, next);

			joint.previousTail = joint.currentTail;
			joint.currentTail = hasCenter ? Transform(next, centerInverse) : next;
			current = next;
		}

		// 骨を、今の先の位置へ向ける
		Vector3 to = current - position;
		if (LengthSquared(to) < 1e-12f) {
			continue;
		}
		to = Normalize(to);
		const Quaternion delta = DirectionToDirection(boneAxis, to);
		const Quaternion worldRotation = Multiply(delta, restRotation);
		const Quaternion local = Normalize(Multiply(Inverse(parentRotation), worldRotation));
		animator.SetNodeLocalRotation(static_cast<size_t>(joint.node), local);
	}
}

void SpringBoneSystem::Collide(const Animator& animator, const Matrix4x4& objectWorld, const Joint& joint, const Vector3& jointPosition, float length, float scale, Vector3& tail) const {
	const float hitRadius = joint.params.hitRadius * scale * (std::max)(chainSettings_[joint.chain].hitRadius, 0.0f);
	for (int32_t index : chainColliders_[joint.chain]) {
		const SpringCollider& collider = colliders_[static_cast<size_t>(index)];
		const Matrix4x4 world = SceneWorld(animator, collider.node, objectWorld);
		const float radius = collider.radius * ScaleOf(world) + hitRadius;
		const Vector3 start = Transform(collider.offset, world);
		const Vector3 point = collider.shape == SpringColliderShape::kCapsule
			? ClosestPointOnSegment(start, Transform(collider.tail, world), tail)
			: start;
		const Vector3 away = tail - point;
		const float distance = Length(away);
		if (distance >= radius || distance < 1e-8f) {
			continue;
		}
		// 当たり判定の表面まで押し出し、骨の長さを保つ
		tail = point + away * (radius / distance);
		Vector3 direction = tail - jointPosition;
		if (LengthSquared(direction) > 1e-12f) {
			tail = jointPosition + Normalize(direction) * length;
		}
	}
}

void SpringBoneSystem::GetColliderShapes(const Animator& animator, const Matrix4x4& objectWorld, std::vector<ColliderShape>& out) const {
	out.clear();
	for (const SpringCollider& collider : colliders_) {
		if (collider.node < 0 || static_cast<size_t>(collider.node) >= animator.GetNodeCount()) {
			continue;
		}
		const Matrix4x4 world = SceneWorld(animator, collider.node, objectWorld);
		ColliderShape shape;
		shape.start = Transform(collider.offset, world);
		shape.end = collider.shape == SpringColliderShape::kCapsule ? Transform(collider.tail, world) : shape.start;
		shape.radius = collider.radius * ScaleOf(world);
		out.push_back(shape);
	}
}

} // namespace Engine
