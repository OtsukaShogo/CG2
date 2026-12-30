#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "Animation/AnimationClip.h"
#include "Asset/GltfLoader.h"
#include "Math/Matrix4x4.h"

namespace Engine {

/// <summary>
/// 骨（ノード）の姿勢を、アニメーションで動かす（1体ごとに 1つ持つ。モデルとアニメーションは共有する）。
/// Bind で骨格（ノードの親子と、読み込んだときの姿勢）を受け取り、Play したアニメーションを、Update で進める。
/// 結果は、ノードごとのワールド行列（GetNodeWorlds）と、スキンごとの骨の行列（ComputeSkinMatrices）として取り出す。
/// GPU は使わない（テストでも動く）
/// </summary>
class Animator {
public:
	/// <summary>
	/// 骨格を受け取る（読み込んだときの姿勢に戻る。再生中のアニメーションは止まる）
	/// </summary>
	/// <param name="nodes">ノード（モデルの GetNodes）</param>
	/// <param name="skins">スキン（モデルの GetSkins）</param>
	void Bind(const std::vector<GltfNode>& nodes, const std::vector<GltfSkin>& skins);

	/// <summary>
	/// 骨格を受け取っているか（ノードが 1つ以上あるか）
	/// </summary>
	[[nodiscard]] bool IsBound() const { return !rest_.empty(); }

	/// <summary>
	/// アニメーションを、最初から再生する（nullptr なら Stop と同じ）
	/// </summary>
	/// <param name="clip">アニメーション</param>
	/// <param name="loop">最後まで行ったら、最初に戻るか</param>
	void Play(std::shared_ptr<const AnimationClip> clip, bool loop = true);

	/// <summary>
	/// 今の姿勢から、なめらかに別のアニメーションへ切り替える（fadeDuration 秒かけて混ぜる。0 以下なら Play と同じ）。
	/// 新しいアニメーションは最初から再生する。nullptr なら、読み込んだときの姿勢へ戻っていく
	/// </summary>
	/// <param name="clip">次のアニメーション</param>
	/// <param name="fadeDuration">切り替えにかける時間（秒）</param>
	/// <param name="loop">最後まで行ったら、最初に戻るか</param>
	void CrossFade(std::shared_ptr<const AnimationClip> clip, float fadeDuration, bool loop = true);

	/// <summary>
	/// 混ぜ合わせ（ブレンド）の 1 つ。threshold は、値（速さなど）がいくつのとき、このアニメーションだけになるか
	/// </summary>
	struct BlendEntry {
		std::shared_ptr<const AnimationClip> clip;
		float threshold = 0.0f;
	};
	/// <summary>
	/// 値で混ぜるアニメーションを再生する（歩く・走るなど）。値に近い 2 つを、値の近さで混ぜる。
	/// 長さの違うアニメーションも、進み具合（0〜1）をそろえて進めるので、足の動きがずれない（どれも同じ足から始まるものにする）。
	/// 例: PlayBlend({ { idle, 0.0f }, { walk, 1.5f }, { run, 4.0f } }, speed);
	/// </summary>
	void PlayBlend(std::vector<BlendEntry> entries, float parameter, bool loop = true);
	/// <summary>
	/// 今の姿勢から、値で混ぜるアニメーションへ、なめらかに切り替える（CrossFade の混ぜ合わせ版）
	/// </summary>
	void CrossFadeBlend(std::vector<BlendEntry> entries, float parameter, float fadeDuration, bool loop = true);
	/// <summary>
	/// 混ぜる値を変える（PlayBlend / CrossFadeBlend で再生しているとき）
	/// </summary>
	void SetBlendParameter(float value) { blendParameter_ = value; }
	[[nodiscard]] float GetBlendParameter() const { return blendParameter_; }
	/// <summary>
	/// 値で混ぜるアニメーションを再生しているか
	/// </summary>
	[[nodiscard]] bool IsBlending() const { return !blend_.empty(); }
	[[nodiscard]] const std::vector<BlendEntry>& GetBlendEntries() const { return blend_; }
	/// <summary>
	/// 値で、混ぜる 2 つ（first・second の番号）と、second の割合（0〜1）を求める（entries は threshold の小さい順）
	/// </summary>
	static void FindBlendPair(const std::vector<BlendEntry>& entries, float parameter, size_t& first, size_t& second, float& weight);
	/// <summary>
	/// 値で混ぜたときの、1 周の長さ（秒。2 つの長さを、割合で混ぜたもの）
	/// </summary>
	[[nodiscard]] static float BlendDuration(const std::vector<BlendEntry>& entries, float parameter);

	/// <summary>
	/// 切り替えの途中か
	/// </summary>
	[[nodiscard]] bool IsFading() const { return fadeDuration_ > 0.0f; }

	/// <summary>
	/// 切り替えの途中の、新しいほうの割合（0〜1。切り替え中でなければ 1。姿勢を混ぜるときと同じ、なめらかな値）
	/// </summary>
	[[nodiscard]] float GetFadeWeight() const {
		if (!IsFading()) {
			return 1.0f;
		}
		float w = fadeElapsed_ / fadeDuration_;
		w = w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
		return w * w * (3.0f - 2.0f * w); // 始まりと終わりを、なめらかに
	}
	/// <summary>
	/// 今のアニメーションの中での時間（秒。値で混ぜているときは、いちばん強く混ぜているアニメーション（GetClip）の中での時間）。
	/// 表情のタイムラインなど、アニメーションの時間に合わせるもの用
	/// </summary>
	[[nodiscard]] float GetClipTime() const { return !blend_.empty() && clip_ ? blendPhase_ * clip_->duration : time_; }
	/// <summary>
	/// 切り替えの途中の、前のアニメーションと、その中での時間（切り替え中でなければ nullptr）
	/// </summary>
	[[nodiscard]] const AnimationClip* GetPreviousClip() const { return IsFading() ? previousClip_.get() : nullptr; }
	[[nodiscard]] float GetPreviousClipTime() const {
		return !previousBlend_.empty() && previousClip_ ? previousBlendPhase_ * previousClip_->duration : previousTime_;
	}

	/// <summary>
	/// 今のアニメーションのイベント（決まった時間に起こすもの）を設定する。Play / CrossFade のあとに呼ぶ（Play / CrossFade で空になる）
	/// </summary>
	void SetEvents(std::vector<AnimationEvent> events) { events_ = std::move(events); }

	/// <summary>
	/// 直前の Update で、時間を通り過ぎたイベントの名前（起きた順）
	/// </summary>
	[[nodiscard]] const std::vector<std::string>& GetFiredEvents() const { return firedEvents_; }

	/// <summary>
	/// 再生をやめて、読み込んだときの姿勢に戻す
	/// </summary>
	void Stop();

	void SetLoop(bool loop) { loop_ = loop; }
	[[nodiscard]] bool IsLooping() const { return loop_; }

	/// <summary>
	/// ループのつなぎ目を混ぜる時間（秒。0 で混ぜない）。最後と最初の姿勢が違うアニメーション（VRMA のサンプルなど）を
	/// ループしたとき、最後の姿勢から最初の姿勢へ、この時間でなめらかにつなぐ（体が飛ばず、揺れものも大きく揺れない）。
	/// 最初と最後が同じアニメーション（歩きのくり返しなど）は、混ぜない
	/// </summary>
	void SetLoopBlendTime(float seconds) { loopBlendTime_ = seconds < 0.0f ? 0.0f : seconds; }
	[[nodiscard]] float GetLoopBlendTime() const { return loopBlendTime_; }
	static constexpr float kDefaultLoopBlendTime = 0.3f;

	/// <summary>
	/// 再生の速さ（1 で普通、0.5 でゆっくり、負で逆再生）
	/// </summary>
	void SetSpeed(float speed) { speed_ = speed; }
	[[nodiscard]] float GetSpeed() const { return speed_; }

	/// <summary>
	/// 一時停止する（時間が進まない。姿勢はそのまま）
	/// </summary>
	void SetPaused(bool paused) { paused_ = paused; }
	[[nodiscard]] bool IsPaused() const { return paused_; }

	/// <summary>
	/// 再生する位置（秒）を変える。ループするときは、長さの中に収める
	/// </summary>
	void SetTime(float time);
	[[nodiscard]] float GetTime() const { return time_; }

	/// <summary>
	/// 今のアニメーションの長さ（秒。再生していなければ 0）
	/// </summary>
	[[nodiscard]] float GetDuration() const { return !blend_.empty() ? BlendDuration(blend_, blendParameter_) : (clip_ ? clip_->duration : 0.0f); }

	[[nodiscard]] const std::shared_ptr<const AnimationClip>& GetClip() const { return clip_; }

	/// <summary>
	/// ループしないアニメーションが、最後まで行ったか
	/// </summary>
	[[nodiscard]] bool IsFinished() const;

	/// <summary>
	/// 時間を進めて、姿勢を求める（毎フレーム 1回呼ぶ）
	/// </summary>
	/// <param name="deltaTime">進める時間（秒）</param>
	void Update(float deltaTime);

	/// <summary>
	/// 今の時間の姿勢を、求め直す（時間は進めない）
	/// </summary>
	void Evaluate();

	/// <summary>
	/// ノードごとのワールド行列（モデルの原点から見た変換。Update / Evaluate のあとの値）
	/// </summary>
	[[nodiscard]] const std::vector<Matrix4x4>& GetNodeWorlds() const { return worlds_; }

	/// <summary>
	/// スキンの、骨ごとの行列（バインドポーズの逆行列 × 骨のワールド行列）を求める。
	/// 頂点に掛けると、今の姿勢に動いた位置になる（骨の番号は、スキンの joints の並び）
	/// </summary>
	/// <param name="skin">スキンの番号</param>
	/// <param name="out">骨ごとの行列（スキンの番号が範囲外なら、空）</param>
	void ComputeSkinMatrices(size_t skin, std::vector<Matrix4x4>& out) const;

	/// <summary>
	/// ノードの親の番号（親がなければ -1）
	/// </summary>
	[[nodiscard]] int32_t GetParent(size_t node) const { return node < rest_.size() ? rest_[node].parent : -1; }

	/// <summary>
	/// 骨として使われているノードか（どれかのスキンの joints に入っている）
	/// </summary>
	[[nodiscard]] bool IsJoint(size_t node) const { return node < isJoint_.size() && isJoint_[node] != 0; }

	[[nodiscard]] size_t GetNodeCount() const { return rest_.size(); }

	/// <summary>
	/// 姿勢を決めたあと（Update・Evaluate の後）に、ノードの回転を変える（揺れものなど）。このノードと、その下のワールド行列も直す。
	/// 次の Evaluate で、アニメーションの姿勢に戻る
	/// </summary>
	void SetNodeLocalRotation(size_t node, const Quaternion& rotate);

	/// <summary>
	/// 今のノードの回転（親から見た向き）・読み込んだときの回転と位置
	/// </summary>
	[[nodiscard]] const Quaternion& GetNodeLocalRotation(size_t node) const { return rotates_[node]; }
	[[nodiscard]] const Quaternion& GetRestRotation(size_t node) const { return rest_[node].rotate; }
	[[nodiscard]] const Vector3& GetRestTranslation(size_t node) const { return rest_[node].translate; }
	[[nodiscard]] bool HasMatrix(size_t node) const { return node < rest_.size() && rest_[node].hasMatrix; }
	[[nodiscard]] const std::vector<int32_t>& GetChildren(size_t node) const { return children_[node]; }
	[[nodiscard]] size_t GetSkinCount() const { return skins_.size(); }

private:
	// 読み込んだときの、ノードの姿勢
	struct RestNode {
		int32_t parent = -1;
		Vector3 translate = { 0.0f, 0.0f, 0.0f };
		Quaternion rotate;
		Vector3 scale = { 1.0f, 1.0f, 1.0f };
		Matrix4x4 localMatrix = MakeIdentity4x4();
		bool hasMatrix = false; // ファイルに行列で書かれていた（アニメーションで動かさない）
	};
	// スキン（骨の番号と、バインドポーズの逆行列）
	struct Skin {
		std::vector<int32_t> joints;
		std::vector<Matrix4x4> inverseBindMatrices;
	};

	std::vector<RestNode> rest_;
	std::vector<int32_t> order_;       // 親が子より先に来る並び
	std::vector<std::vector<int32_t>> children_; // ノードごとの子
	std::vector<int32_t> updateStack_; // SetNodeLocalRotation の作業用
	std::vector<Skin> skins_;
	std::vector<uint8_t> isJoint_;

	std::vector<Vector3> translates_;  // 今の姿勢（ノードごと）
	std::vector<Quaternion> rotates_;
	std::vector<Vector3> scales_;
	std::vector<Matrix4x4> worlds_;

	// アニメーションの時間の範囲 (from, to] で、通り過ぎたイベントを firedEvents_ に足す
	void CollectEvents(float from, float delta);
	// アニメーションの姿勢を、ノードごとの位置・回転・大きさに書き込む（読み込んだときの姿勢から始める）
	void SampleLayer(const AnimationClip* clip, float time, std::vector<Vector3>& translates, std::vector<Quaternion>& rotates, std::vector<Vector3>& scales) const;
	// 今のアニメーションの最初と最後が、同じ姿勢か（ループしても、つなぎ目がないか。アニメーションごとに 1回だけ調べる）
	[[nodiscard]] bool IsSeamlessLoop();
	float loopBlendTime_ = kDefaultLoopBlendTime;
	std::shared_ptr<const AnimationClip> seamCheckedClip_; // 調べたアニメーション（同じアドレスに別のものができても、取り違えないよう持っておく）
	bool seamless_ = true;
	// 値で混ぜるアニメーションの姿勢（進み具合 phase は 0〜1）
	void SampleBlend(const std::vector<BlendEntry>& entries, float parameter, float phase,
		std::vector<Vector3>& translates, std::vector<Quaternion>& rotates, std::vector<Vector3>& scales);
	// 今の再生を「前のもの」にする（CrossFade の始め）
	void MoveCurrentToPrevious();
	// 値で混ぜるアニメーション（空なら、clip_ を 1 つだけ再生している）
	std::vector<BlendEntry> blend_;
	float blendParameter_ = 0.0f;
	float blendPhase_ = 0.0f; // 進み具合（0〜1）
	std::vector<BlendEntry> previousBlend_;
	float previousBlendParameter_ = 0.0f;
	float previousBlendPhase_ = 0.0f;
	std::vector<Vector3> blendTranslates_; // 混ぜるときの作業用
	std::vector<Quaternion> blendRotates_;
	std::vector<Vector3> blendScales_;

	// 時間を進める（ループ・止まるところの扱い込み）
	[[nodiscard]] static float AdvanceTime(float time, float delta, float duration, bool loop);

	std::shared_ptr<const AnimationClip> clip_;
	float time_ = 0.0f;
	float speed_ = 1.0f;
	bool loop_ = true;
	bool paused_ = false;
	bool justStarted_ = false;          // 再生を始めたばかり（時間 0 のイベントも起こす）
	std::vector<AnimationEvent> events_;
	std::vector<std::string> firedEvents_;

	// 切り替えの前のアニメーション（切り替えの間だけ、一緒に進めて混ぜる）
	std::shared_ptr<const AnimationClip> previousClip_;
	float previousTime_ = 0.0f;
	float previousSpeed_ = 1.0f;
	bool previousLoop_ = true;
	float fadeDuration_ = 0.0f;         // 0 なら、切り替え中ではない
	float fadeElapsed_ = 0.0f;
	std::vector<Vector3> previousTranslates_;
	std::vector<Quaternion> previousRotates_;
	std::vector<Vector3> previousScales_;
};

} // namespace Engine
