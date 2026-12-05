#include "PhaseDirector.h"
#include <algorithm>

namespace Shooter {

void PhaseDirector::Start() {
	stage_ = PhaseStage::kBattle;
	phaseIndex_ = 0;
	clearedCount_ = 0;
	elapsed_ = 0.0f;
}

PhaseUpdateResult PhaseDirector::Update(float deltaTime, const PhaseFlowParams& flow) {
	PhaseUpdateResult result;
	if (stage_ == PhaseStage::kCleared || flow.phases.empty()) {
		return result;
	}
	const int phaseCount = static_cast<int>(flow.phases.size());
	// 遊びながらフェーズを減らした場合も、範囲の外を指さないように
	phaseIndex_ = (std::min)(phaseIndex_, phaseCount - 1);
	elapsed_ += (std::max)(deltaTime, 0.0f);

	// 1回の更新で、いくつかの区切りを越えることがある（処理落ちや、合間が0秒の場合）。区切りの数ぶんだけ、繰り返す
	for (int step = 0; step < phaseCount * 2 + 1; ++step) {
		if (stage_ == PhaseStage::kBattle) {
			const float duration = flow.phases[static_cast<size_t>(phaseIndex_)].duration;
			if (elapsed_ < duration) {
				break;
			}
			elapsed_ -= duration;
			++clearedCount_;
			result.phaseEnded = true;
			if (phaseIndex_ >= phaseCount - 1) {
				stage_ = PhaseStage::kCleared;
				elapsed_ = 0.0f;
				result.cleared = true;
				break;
			}
			stage_ = PhaseStage::kBreak;
		} else if (stage_ == PhaseStage::kBreak) {
			if (elapsed_ < flow.breakTime) {
				break;
			}
			elapsed_ -= flow.breakTime;
			if (phaseIndex_ >= phaseCount - 1) {
				// 合間の間に、フェーズが減って、次がなくなった
				stage_ = PhaseStage::kCleared;
				elapsed_ = 0.0f;
				result.cleared = true;
				break;
			}
			++phaseIndex_;
			stage_ = PhaseStage::kBattle;
			result.phaseStarted = true;
		} else {
			break;
		}
	}
	return result;
}

PhaseUpdateResult PhaseDirector::SkipBattle(const PhaseFlowParams& flow) {
	if (stage_ != PhaseStage::kBattle || flow.phases.empty()) {
		return PhaseUpdateResult{};
	}
	elapsed_ = (std::max)(elapsed_, GetCurrentPhase(flow).duration);
	return Update(0.0f, flow);
}

float PhaseDirector::GetPhaseProgress(const PhaseFlowParams& flow) const {
	if (stage_ != PhaseStage::kBattle || flow.phases.empty()) {
		return 1.0f;
	}
	const float duration = GetCurrentPhase(flow).duration;
	return duration > 0.0f ? (std::clamp)(elapsed_ / duration, 0.0f, 1.0f) : 1.0f;
}

float PhaseDirector::GetBattleTimeLeft(const PhaseFlowParams& flow) const {
	if (stage_ != PhaseStage::kBattle || flow.phases.empty()) {
		return 0.0f;
	}
	return (std::max)(0.0f, GetCurrentPhase(flow).duration - elapsed_);
}

const PhaseParams& PhaseDirector::GetCurrentPhase(const PhaseFlowParams& flow) const {
	const int last = static_cast<int>(flow.phases.size()) - 1;
	return flow.phases[static_cast<size_t>((std::clamp)(phaseIndex_, 0, (std::max)(last, 0)))];
}

} // namespace Shooter
