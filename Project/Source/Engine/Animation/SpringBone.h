#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Animation/SpringBoneData.h"
#include "Animation/SpringBoneProfile.h"
#include "Math/Matrix4x4.h"
#include "Math/Quaternion.h"
#include "Math/Vector3.h"

namespace Engine {

class Animator;

/// <summary>
/// 揺れの調整（VRM で決めた値に掛ける倍率など）
/// </summary>
struct SpringBoneSettings {
	bool enabled = true;        //!< 揺らすか（false なら、アニメーションの姿勢のまま）
	float stiffnessScale = 1.0f; //!< 硬さの倍率（大きいほど、元の向きに早く戻る）
	float gravityScale = 1.0f;   //!< 重力の倍率
	float dragScale = 1.0f;      //!< 空気抵抗の倍率（大きいほど、揺れがすぐ収まる）
};

/// <summary>
/// 揺れもの（スプリングボーン）を動かす。VRM の SpringBone と同じ計算をする:
/// 骨の先を、慣性（前のフレームからの動き）・硬さ（元の向きに戻る力）・重力で動かし、骨の長さを保ち、
/// 当たり判定（球・カプセル）の外に押し出してから、骨をその向きに回す。
///
/// 使い方: Setup（モデルの揺れものと、骨を渡した Animator）→ 毎フレーム、Animator の Update の後に Update。
/// 決まった刻み（1/60 秒）で計算するので、フレームの時間がばらついても、揺れ方は変わらない
/// </summary>
class SpringBoneSystem {
public:
	static constexpr float kStepTime = 1.0f / 60.0f; //!< 1 回の計算で進める時間
	static constexpr int kMaxStepsPerUpdate = 4;     //!< 1 回の Update で計算する、いちばん多い回数（重いときに、さらに重くならないように）
	static constexpr float kResetDeltaTime = 0.25f;  //!< これより長い時間が空いたら、揺れを最初からにする（読み込みで止まったときなど）
	static constexpr float kVirtualTailLength = 0.07f; //!< 先の骨がない骨の、先までの長さ（VRM の決まり）

	/// <summary>
	/// 揺れものの設定と、骨を渡した Animator から準備する（Animator の Bind の後に呼ぶ）
	/// </summary>
	void Setup(const SpringBoneData& data, const Animator& animator);

	/// <summary>
	/// 揺れる骨がないか
	/// </summary>
	[[nodiscard]] bool IsEmpty() const { return joints_.empty(); }

	/// <summary>
	/// 揺れを最初からにする（次の Update で、今の姿勢から始める）
	/// </summary>
	void Reset() { needsReset_ = true; }

	/// <summary>
	/// 揺れを計算して、Animator の骨を回す（Animator の Update・Evaluate の後に、毎フレーム呼ぶ）
	/// </summary>
	/// <param name="animator">骨を回す Animator（Setup で渡したものと同じ骨格）</param>
	/// <param name="objectWorld">モデルのワールド行列（モデルを動かしたときも揺れるように）</param>
	/// <param name="deltaTime">前のフレームからの時間（秒）</param>
	void Update(Animator& animator, const Matrix4x4& objectWorld, float deltaTime);

	[[nodiscard]] SpringBoneSettings& GetSettings() { return settings_; }
	[[nodiscard]] const SpringBoneSettings& GetSettings() const { return settings_; }

	/// <summary>
	/// モデルの揺れものの設定（髪・胸・服・VRM の名前ごとの倍率）を使う。GetSettings の倍率と掛け合わせる。
	/// 毎フレーム呼んでよい（揺らさないにした列を、また揺らすときは、その列だけ最初から）
	/// </summary>
	void SetProfile(const SpringBoneProfile& profile);

	/// <summary>
	/// VRM の名前ごとの、骨の列のまとまり（出てきた順。エディタの一覧用）
	/// </summary>
	struct Group {
		std::string name;
		size_t chainCount = 0; //!< 列の数
		size_t jointCount = 0; //!< 揺れる骨の数
	};
	[[nodiscard]] const std::vector<Group>& GetGroups() const { return groups_; }

	/// <summary>
	/// 揺れる骨の数・当たり判定の数
	/// </summary>
	[[nodiscard]] size_t GetJointCount() const { return joints_.size(); }
	[[nodiscard]] size_t GetColliderCount() const { return colliders_.size(); }

	/// <summary>
	/// ワールド空間の当たり判定（表示用。球は start と end が同じ）
	/// </summary>
	struct ColliderShape {
		Vector3 start;
		Vector3 end;
		float radius = 0.0f;
	};
	void GetColliderShapes(const Animator& animator, const Matrix4x4& objectWorld, std::vector<ColliderShape>& out) const;

private:
	// 揺れる骨 1 本の、準備した値と、今の状態
	struct Joint {
		int32_t node = -1;
		int32_t parent = -1;           // 親のノード（ワールドの回転を取る）
		Vector3 tailLocal;             // 骨のローカル空間での、骨の先の位置（次の骨の位置か、7cm 先）
		Quaternion initialRotation;    // 読み込んだときの回転（硬さで戻る向き）
		SpringJoint params;
		size_t chain = 0;
		int32_t center = -1;
		Vector3 currentTail;           // 骨の先の、今の位置（center の空間。center がなければワールド）
		Vector3 previousTail;          // 1 回前の位置
	};

	// ワールド行列（モデルの分も掛けたもの）
	[[nodiscard]] static Matrix4x4 SceneWorld(const Animator& animator, int32_t node, const Matrix4x4& objectWorld);
	// 骨の先を、今の姿勢の位置にする（揺れを最初からにする）
	void ResetTails(const Animator& animator, const Matrix4x4& objectWorld);
	// 1 回分を計算する（simulate が false なら、骨の先は動かさず、骨の向きだけを今の先へ合わせる）
	void Step(Animator& animator, const Matrix4x4& objectWorld, float deltaTime, bool simulate);
	// 骨の先を、当たり判定の外に押し出す
	void Collide(const Animator& animator, const Matrix4x4& objectWorld, const Joint& joint, const Vector3& jointPosition, float length, float scale, Vector3& tail) const;

	std::vector<Joint> joints_;
	std::vector<SpringCollider> colliders_;
	std::vector<std::vector<int32_t>> chainColliders_; // 列ごとの当たり判定
	std::vector<std::string> chainNames_;              // 列ごとの VRM の名前
	std::vector<SpringGroupSettings> chainSettings_;   // 列ごとの倍率（モデルの設定から）
	std::vector<uint8_t> chainNeedsReset_;             // 揺らすようにしたばかりの列（最初から揺らす）
	std::vector<Group> groups_;
	SpringBoneSettings settings_;
	float accumulator_ = 0.0f;
	bool needsReset_ = true;
};

/// <summary>
/// 行列の回転の部分を、クォータニオンにする（拡大は取り除く。MakeRotateMatrix の逆）
/// </summary>
[[nodiscard]] Quaternion RotationFromMatrix(const Matrix4x4& matrix);

} // namespace Engine
