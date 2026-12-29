#include "Animator.h"

#include <algorithm>
#include <cmath>

#include "Math/TransformMatrix.h"

namespace Engine {

namespace {

	// 回転の Slerp（短いほうを回る）
	Quaternion SlerpShortest(const Quaternion& a, Quaternion b, float t) {
		if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f) {
			b = { -b.x, -b.y, -b.z, -b.w };
		}
		return Slerp(a, b, t);
	}

} // namespace

void Animator::Bind(const std::vector<GltfNode>& nodes, const std::vector<GltfSkin>& skins) {
	const size_t count = nodes.size();
	rest_.assign(count, RestNode{});
	for (size_t i = 0; i < count; ++i) {
		const GltfNode& node = nodes[i];
		RestNode& rest = rest_[i];
		rest.parent = (node.parent >= 0 && static_cast<size_t>(node.parent) < count) ? node.parent : -1;
		rest.translate = node.translate;
		rest.rotate = node.rotate;
		rest.scale = node.scale;
		rest.localMatrix = node.localMatrix;
		rest.hasMatrix = node.hasMatrix;
	}

	// 親が先に来る並び（根元から、子へ）
	order_.clear();
	order_.reserve(count);
	std::vector<std::vector<int32_t>>& children = children_;
	children.assign(count, {});
	for (size_t i = 0; i < count; ++i) {
		if (rest_[i].parent >= 0) {
			children[static_cast<size_t>(rest_[i].parent)].push_back(static_cast<int32_t>(i));
		} else {
			order_.push_back(static_cast<int32_t>(i));
		}
	}
	for (size_t head = 0; head < order_.size(); ++head) {
		for (int32_t child : children[static_cast<size_t>(order_[head])]) {
			order_.push_back(child);
		}
	}

	skins_.clear();
	isJoint_.assign(count, 0);
	for (const GltfSkin& source : skins) {
		Skin skin;
		skin.joints = source.joints;
		skin.inverseBindMatrices = source.inverseBindMatrices;
		skin.inverseBindMatrices.resize(skin.joints.size(), MakeIdentity4x4());
		for (int32_t joint : skin.joints) {
			if (joint >= 0 && static_cast<size_t>(joint) < count) {
				isJoint_[static_cast<size_t>(joint)] = 1;
			}
		}
		skins_.push_back(std::move(skin));
	}

	clip_.reset();
	blend_.clear();
	previousBlend_.clear();
	time_ = 0.0f;
	paused_ = false;
	events_.clear();
	firedEvents_.clear();
	previousClip_.reset();
	fadeDuration_ = 0.0f;
	fadeElapsed_ = 0.0f;
	worlds_.assign(count, MakeIdentity4x4());
	Evaluate();
}

void Animator::Play(std::shared_ptr<const AnimationClip> clip, bool loop) {
	blend_.clear();
	previousBlend_.clear();
	clip_ = std::move(clip);
	loop_ = loop;
	time_ = 0.0f;
	paused_ = false;
	justStarted_ = true;
	events_.clear();
	previousClip_.reset();
	fadeDuration_ = 0.0f;
	fadeElapsed_ = 0.0f;
	Evaluate();
}

void Animator::CrossFade(std::shared_ptr<const AnimationClip> clip, float fadeDuration, bool loop) {
	if (fadeDuration <= 0.0f) {
		Play(std::move(clip), loop);
		return;
	}
	// 今のアニメーションを「前のもの」にして、新しいアニメーションと混ぜていく
	// （切り替えの途中でまた切り替えたときは、今の新しいほうを前のものにする）
	MoveCurrentToPrevious();
	clip_ = std::move(clip);
	loop_ = loop;
	time_ = 0.0f;
	paused_ = false;
	justStarted_ = true;
	events_.clear();
	fadeDuration_ = fadeDuration;
	fadeElapsed_ = 0.0f;
	Evaluate();
}

void Animator::MoveCurrentToPrevious() {
	previousClip_ = clip_;
	previousTime_ = time_;
	previousSpeed_ = speed_;
	previousLoop_ = loop_;
	previousBlend_ = std::move(blend_);
	previousBlendParameter_ = blendParameter_;
	previousBlendPhase_ = blendPhase_;
	blend_.clear();
}

void Animator::PlayBlend(std::vector<BlendEntry> entries, float parameter, bool loop) {
	Play(nullptr, loop);
	CrossFadeBlend(std::move(entries), parameter, 0.0f, loop);
}

void Animator::CrossFadeBlend(std::vector<BlendEntry> entries, float parameter, float fadeDuration, bool loop) {
	// アニメーションのないものは外し、threshold の小さい順に並べる
	entries.erase(std::remove_if(entries.begin(), entries.end(), [](const BlendEntry& entry) { return entry.clip == nullptr; }), entries.end());
	std::stable_sort(entries.begin(), entries.end(), [](const BlendEntry& a, const BlendEntry& b) { return a.threshold < b.threshold; });
	if (entries.empty()) {
		CrossFade(nullptr, fadeDuration, loop);
		return;
	}
	if (fadeDuration > 0.0f) {
		MoveCurrentToPrevious();
		fadeDuration_ = fadeDuration;
		fadeElapsed_ = 0.0f;
	} else {
		previousClip_.reset();
		previousBlend_.clear();
		fadeDuration_ = 0.0f;
		fadeElapsed_ = 0.0f;
	}
	blend_ = std::move(entries);
	blendParameter_ = parameter;
	blendPhase_ = 0.0f;
	clip_ = blend_.front().clip; // GetClip 用（混ぜていない 1 つめ）
	loop_ = loop;
	time_ = 0.0f;
	paused_ = false;
	justStarted_ = true;
	events_.clear();
	Evaluate();
}

void Animator::FindBlendPair(const std::vector<BlendEntry>& entries, float parameter, size_t& first, size_t& second, float& weight) {
	first = 0;
	second = 0;
	weight = 0.0f;
	if (entries.size() <= 1 || parameter <= entries.front().threshold) {
		return;
	}
	if (parameter >= entries.back().threshold) {
		first = second = entries.size() - 1;
		return;
	}
	for (size_t i = 0; i + 1 < entries.size(); ++i) {
		const float a = entries[i].threshold;
		const float b = entries[i + 1].threshold;
		if (parameter >= a && parameter <= b) {
			first = i;
			second = i + 1;
			weight = b - a > 1.0e-6f ? (parameter - a) / (b - a) : 1.0f;
			return;
		}
	}
}

float Animator::BlendDuration(const std::vector<BlendEntry>& entries, float parameter) {
	if (entries.empty()) {
		return 0.0f;
	}
	size_t first = 0;
	size_t second = 0;
	float weight = 0.0f;
	FindBlendPair(entries, parameter, first, second, weight);
	const float a = entries[first].clip ? entries[first].clip->duration : 0.0f;
	const float b = entries[second].clip ? entries[second].clip->duration : 0.0f;
	return a + (b - a) * weight;
}

void Animator::SampleBlend(const std::vector<BlendEntry>& entries, float parameter, float phase,
	std::vector<Vector3>& translates, std::vector<Quaternion>& rotates, std::vector<Vector3>& scales) {
	size_t first = 0;
	size_t second = 0;
	float weight = 0.0f;
	FindBlendPair(entries, parameter, first, second, weight);
	const AnimationClip* a = entries[first].clip.get();
	SampleLayer(a, phase * a->duration, translates, rotates, scales);
	if (first == second || weight <= 0.0f) {
		return;
	}
	const AnimationClip* b = entries[second].clip.get();
	SampleLayer(b, phase * b->duration, blendTranslates_, blendRotates_, blendScales_);
	for (size_t i = 0; i < translates.size(); ++i) {
		const Vector3& at = translates[i];
		const Vector3& bt = blendTranslates_[i];
		translates[i] = { at.x + (bt.x - at.x) * weight, at.y + (bt.y - at.y) * weight, at.z + (bt.z - at.z) * weight };
		const Vector3& as = scales[i];
		const Vector3& bs = blendScales_[i];
		scales[i] = { as.x + (bs.x - as.x) * weight, as.y + (bs.y - as.y) * weight, as.z + (bs.z - as.z) * weight };
		rotates[i] = SlerpShortest(rotates[i], blendRotates_[i], weight);
	}
}

// 進み具合（0〜1）を進める
static float AdvancePhase(float phase, float delta, float duration, bool loop) {
	if (duration <= 0.0f) {
		return 0.0f;
	}
	phase += delta / duration;
	if (loop) {
		phase = phase - std::floor(phase);
		return phase;
	}
	return phase < 0.0f ? 0.0f : (phase > 1.0f ? 1.0f : phase);
}

void Animator::Stop() {
	blend_.clear();
	previousBlend_.clear();
	clip_.reset();
	time_ = 0.0f;
	events_.clear();
	previousClip_.reset();
	fadeDuration_ = 0.0f;
	Evaluate();
}

float Animator::AdvanceTime(float time, float delta, float duration, bool loop) {
	time += delta;
	if (duration <= 0.0f) {
		return 0.0f;
	}
	if (loop) {
		time = std::fmod(time, duration);
		return time < 0.0f ? time + duration : time;
	}
	return time < 0.0f ? 0.0f : (time > duration ? duration : time);
}

void Animator::CollectEvents(float from, float delta) {
	const float duration = GetDuration();
	if (events_.empty() || duration <= 0.0f) {
		return;
	}
	const bool includeStart = justStarted_;
	auto fire = [&](float begin, float end, bool includeBegin) {
		// [begin, end] の中のイベント（begin を含むかは includeBegin）
		for (const AnimationEvent& event : events_) {
			const bool afterBegin = includeBegin ? event.time >= begin : event.time > begin;
			if (afterBegin && event.time <= end) {
				firedEvents_.push_back(event.name);
			}
		}
	};
	if (delta >= 0.0f) {
		float to = from + delta;
		if (!loop_) {
			fire(from, (std::min)(to, duration), includeStart);
			return;
		}
		// ループ: 最後まで行ったら、最初から続ける（1回の Update で何周しても、1周分まで）
		if (to <= duration) {
			fire(from, to, includeStart);
		} else {
			fire(from, duration, includeStart);
			to = std::fmod(to, duration);
			fire(0.0f, to, true);
		}
	} else {
		// 逆再生: (to, from] を、後ろ向きに
		float to = from + delta;
		for (auto it = events_.rbegin(); it != events_.rend(); ++it) {
			const float t = it->time;
			if ((t < from || (includeStart && t == from)) && t >= (std::max)(to, 0.0f)) {
				firedEvents_.push_back(it->name);
			}
		}
		if (loop_ && to < 0.0f) {
			to += duration;
			for (auto it = events_.rbegin(); it != events_.rend(); ++it) {
				if (it->time <= duration && it->time >= to) {
					firedEvents_.push_back(it->name);
				}
			}
		}
	}
}

void Animator::SetTime(float time) {
	const float duration = GetDuration();
	if (!blend_.empty()) {
		blendPhase_ = duration > 0.0f ? AdvancePhase(0.0f, time, duration, loop_) : 0.0f;
		time_ = blendPhase_ * duration;
		return;
	}
	if (loop_ && duration > 0.0f) {
		time = std::fmod(time, duration);
		if (time < 0.0f) {
			time += duration;
		}
	} else if (duration > 0.0f) {
		time = time < 0.0f ? 0.0f : (time > duration ? duration : time);
	} else {
		time = 0.0f;
	}
	time_ = time;
}

bool Animator::IsFinished() const {
	if (!clip_ || loop_) {
		return false;
	}
	if (!blend_.empty()) {
		return speed_ >= 0.0f ? blendPhase_ >= 1.0f : blendPhase_ <= 0.0f;
	}
	return speed_ >= 0.0f ? time_ >= clip_->duration : time_ <= 0.0f;
}

void Animator::Update(float deltaTime) {
	firedEvents_.clear();
	if (!paused_) {
		if (!blend_.empty()) {
			// 値で混ぜるもの: 進み具合を、混ぜた長さで進める（イベント・ループのつなぎ目は使わない）
			const float duration = BlendDuration(blend_, blendParameter_);
			blendPhase_ = AdvancePhase(blendPhase_, deltaTime * speed_, duration, loop_);
			time_ = blendPhase_ * duration;
			size_t first = 0;
			size_t second = 0;
			float weight = 0.0f;
			FindBlendPair(blend_, blendParameter_, first, second, weight);
			clip_ = blend_[weight < 0.5f ? first : second].clip; // GetClip 用（いちばん強く混ぜているもの）
		} else if (clip_) {
			const float delta = deltaTime * speed_;
			CollectEvents(time_, delta);
			// ループのつなぎ目: 最後と最初の姿勢が違うアニメーションなら、最後の姿勢から最初へ、なめらかに混ぜる
			// （そのままだと、体が一瞬で飛び、揺れものも大きく揺れる）
			const float duration = clip_->duration;
			const bool wraps = loop_ && duration > 0.0f && (delta > 0.0f ? time_ + delta >= duration : time_ + delta < 0.0f);
			if (wraps && loopBlendTime_ > 0.0f && !IsFading() && !IsSeamlessLoop()) {
				previousClip_ = clip_;
				previousTime_ = delta > 0.0f ? duration : 0.0f; // つなぎ目の姿勢のまま止めておく
				previousSpeed_ = 0.0f;
				previousLoop_ = false;
				fadeDuration_ = loopBlendTime_;
				fadeElapsed_ = 0.0f;
			}
			time_ = AdvanceTime(time_, delta, duration, loop_);
		}
		justStarted_ = false;
		// 切り替えの途中: 前のアニメーションも進め、混ぜる割合を上げる
		if (IsFading()) {
			if (!previousBlend_.empty()) {
				previousBlendPhase_ = AdvancePhase(previousBlendPhase_, deltaTime * previousSpeed_,
					BlendDuration(previousBlend_, previousBlendParameter_), previousLoop_);
			} else if (previousClip_) {
				previousTime_ = AdvanceTime(previousTime_, deltaTime * previousSpeed_, previousClip_->duration, previousLoop_);
			}
			fadeElapsed_ += deltaTime;
			if (fadeElapsed_ >= fadeDuration_) {
				previousClip_.reset();
				previousBlend_.clear();
				fadeDuration_ = 0.0f;
				fadeElapsed_ = 0.0f;
			}
		}
	}
	Evaluate();
}

bool Animator::IsSeamlessLoop() {
	if (seamCheckedClip_ != clip_) {
		// 最初と最後の姿勢を比べる（回転は 2 度・位置は 5mm より違えば、つなぎ目がある）
		seamCheckedClip_ = clip_;
		seamless_ = true;
		if (clip_ != nullptr && clip_->duration > 0.0f) {
			std::vector<Vector3> startT, endT, startS, endS;
			std::vector<Quaternion> startR, endR;
			SampleLayer(clip_.get(), 0.0f, startT, startR, startS);
			SampleLayer(clip_.get(), clip_->duration, endT, endR, endS);
			constexpr float kCosHalfAngle = 0.99985f; // cos(1 度)（クォータニオンの内積は、角度の半分の cos）
			constexpr float kDistanceSquared = 0.005f * 0.005f;
			for (size_t i = 0; i < startT.size() && seamless_; ++i) {
				const Quaternion& a = startR[i];
				const Quaternion& b = endR[i];
				const float dot = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
				const Vector3 d = { startT[i].x - endT[i].x, startT[i].y - endT[i].y, startT[i].z - endT[i].z };
				if (dot < kCosHalfAngle || d.x * d.x + d.y * d.y + d.z * d.z > kDistanceSquared) {
					seamless_ = false;
				}
			}
		}
	}
	return seamless_;
}

void Animator::SampleLayer(const AnimationClip* clip, float time, std::vector<Vector3>& translates, std::vector<Quaternion>& rotates, std::vector<Vector3>& scales) const {
	const size_t count = rest_.size();
	translates.resize(count);
	rotates.resize(count);
	scales.resize(count);
	for (size_t i = 0; i < count; ++i) {
		translates[i] = rest_[i].translate;
		rotates[i] = rest_[i].rotate;
		scales[i] = rest_[i].scale;
	}
	if (clip == nullptr) {
		return;
	}
	for (const AnimationChannel& channel : clip->channels) {
		if (channel.node < 0 || static_cast<size_t>(channel.node) >= count || rest_[static_cast<size_t>(channel.node)].hasMatrix) {
			continue;
		}
		const size_t node = static_cast<size_t>(channel.node);
		const Vector4 value = SampleAnimationChannel(channel, time);
		switch (channel.path) {
		case AnimationPath::kTranslation: translates[node] = ToVector3(value); break;
		case AnimationPath::kRotation: rotates[node] = ToQuaternion(value); break;
		case AnimationPath::kScale: scales[node] = ToVector3(value); break;
		}
	}
}

void Animator::SetNodeLocalRotation(size_t node, const Quaternion& rotate) {
	if (node >= rest_.size() || rest_[node].hasMatrix) {
		return;
	}
	rotates_[node] = rotate;
	// このノードと、その下のノードのワールド行列を直す（親が先に来る順に）
	std::vector<int32_t>& stack = updateStack_;
	stack.clear();
	stack.push_back(static_cast<int32_t>(node));
	while (!stack.empty()) {
		const size_t i = static_cast<size_t>(stack.back());
		stack.pop_back();
		const Matrix4x4 local = rest_[i].hasMatrix
			? rest_[i].localMatrix
			: MakeAffineMatrixFromQuaternion(scales_[i], rotates_[i], translates_[i]);
		worlds_[i] = rest_[i].parent < 0 ? local : Multiply(local, worlds_[static_cast<size_t>(rest_[i].parent)]);
		for (int32_t child : children_[i]) {
			stack.push_back(child);
		}
	}
}

void Animator::Evaluate() {
	const size_t count = rest_.size();
	worlds_.resize(count);

	// 今のアニメーションの姿勢（読み込んだときの姿勢から始めて、アニメーションのあるところだけ置き換える）
	if (!blend_.empty()) {
		SampleBlend(blend_, blendParameter_, blendPhase_, translates_, rotates_, scales_);
	} else {
		SampleLayer(clip_.get(), time_, translates_, rotates_, scales_);
	}

	// 切り替えの途中なら、前のアニメーションの姿勢と混ぜる（位置・大きさは直線、回転は Slerp）
	if (IsFading()) {
		if (!previousBlend_.empty()) {
			SampleBlend(previousBlend_, previousBlendParameter_, previousBlendPhase_, previousTranslates_, previousRotates_, previousScales_);
		} else {
			SampleLayer(previousClip_.get(), previousTime_, previousTranslates_, previousRotates_, previousScales_);
		}
		float w = fadeElapsed_ / fadeDuration_;
		w = w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
		w = w * w * (3.0f - 2.0f * w); // 始まりと終わりを、なめらかに
		for (size_t i = 0; i < count; ++i) {
			const Vector3& pt = previousTranslates_[i];
			const Vector3& ct = translates_[i];
			translates_[i] = { pt.x + (ct.x - pt.x) * w, pt.y + (ct.y - pt.y) * w, pt.z + (ct.z - pt.z) * w };
			const Vector3& ps = previousScales_[i];
			const Vector3& cs = scales_[i];
			scales_[i] = { ps.x + (cs.x - ps.x) * w, ps.y + (cs.y - ps.y) * w, ps.z + (cs.z - ps.z) * w };
			rotates_[i] = SlerpShortest(previousRotates_[i], rotates_[i], w);
		}
	}

	// 根元から順に、ワールド行列を求める（このエンジンの行列は、行ベクトルに掛ける形: 子のワールド = 子のローカル × 親のワールド）
	for (int32_t index : order_) {
		const size_t i = static_cast<size_t>(index);
		const Matrix4x4 local = rest_[i].hasMatrix
			? rest_[i].localMatrix
			: MakeAffineMatrixFromQuaternion(scales_[i], rotates_[i], translates_[i]);
		worlds_[i] = rest_[i].parent < 0 ? local : Multiply(local, worlds_[static_cast<size_t>(rest_[i].parent)]);
	}
}

void Animator::ComputeSkinMatrices(size_t skin, std::vector<Matrix4x4>& out) const {
	out.clear();
	if (skin >= skins_.size()) {
		return;
	}
	const Skin& source = skins_[skin];
	out.resize(source.joints.size(), MakeIdentity4x4());
	for (size_t j = 0; j < source.joints.size(); ++j) {
		const int32_t joint = source.joints[j];
		if (joint >= 0 && static_cast<size_t>(joint) < worlds_.size()) {
			out[j] = Multiply(source.inverseBindMatrices[j], worlds_[static_cast<size_t>(joint)]);
		}
	}
}

} // namespace Engine
