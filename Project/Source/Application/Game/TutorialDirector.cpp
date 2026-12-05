#include "TutorialDirector.h"
#include <algorithm>

namespace Shooter {

void TutorialDirector::Start() {
	step_ = TutorialStep::kMove;
	elapsed_ = 0.0f;
	completedElapsed_ = 0.0f;
	completed_ = false;
	progressTime_ = 0.0f;
	count_ = 0;
}

TutorialUpdateResult TutorialDirector::Update(float deltaTime, const TutorialInput& input) {
	TutorialUpdateResult result;
	if (IsFinished()) {
		return result;
	}
	deltaTime = (std::max)(deltaTime, 0.0f);

	// 条件を満たしたあと: 少し待ってから、次の段階へ
	if (completed_) {
		completedElapsed_ += deltaTime;
		if (completedElapsed_ >= kStepGap) {
			step_ = static_cast<TutorialStep>(static_cast<int>(step_) + 1);
			elapsed_ = 0.0f;
			completedElapsed_ = 0.0f;
			completed_ = false;
			progressTime_ = 0.0f;
			count_ = 0;
			result.finished = IsFinished();
			result.stepStarted = !result.finished;
		}
		return result;
	}

	elapsed_ += deltaTime;
	switch (step_) {
	case TutorialStep::kMove:
		if (input.moving) {
			progressTime_ += deltaTime;
		}
		break;
	case TutorialStep::kFire:
		count_ += (std::max)(input.shotsFired, 0);
		break;
	case TutorialStep::kRecall:
		count_ += (std::max)(input.recalls, 0);
		break;
	case TutorialStep::kPowerUp:
		progressTime_ += deltaTime;
		break;
	case TutorialStep::kDefeat:
		count_ += (std::max)(input.enemiesDefeated, 0);
		break;
	default:
		break;
	}
	if (IsGoalReached()) {
		completed_ = true;
		completedElapsed_ = 0.0f;
		result.stepCompleted = true;
	}
	return result;
}

TutorialUpdateResult TutorialDirector::CompleteStep() {
	TutorialUpdateResult result;
	if (IsFinished() || completed_) {
		return result;
	}
	completed_ = true;
	completedElapsed_ = 0.0f;
	result.stepCompleted = true;
	return result;
}

float TutorialDirector::GetProgress() const {
	if (IsFinished() || completed_) {
		return 1.0f;
	}
	float ratio = 0.0f;
	switch (step_) {
	case TutorialStep::kMove:    ratio = progressTime_ / kMoveTime; break;
	case TutorialStep::kFire:    ratio = static_cast<float>(count_) / static_cast<float>(kShotsRequired); break;
	case TutorialStep::kRecall:  ratio = static_cast<float>(count_) / static_cast<float>(kRecallsRequired); break;
	case TutorialStep::kPowerUp: ratio = progressTime_ / kPowerUpTime; break;
	case TutorialStep::kDefeat:  ratio = static_cast<float>(count_) / static_cast<float>(kEnemiesRequired); break;
	default: break;
	}
	return (std::clamp)(ratio, 0.0f, 1.0f);
}

bool TutorialDirector::IsGoalReached() const {
	switch (step_) {
	case TutorialStep::kMove:    return progressTime_ >= kMoveTime;
	case TutorialStep::kFire:    return count_ >= kShotsRequired;
	case TutorialStep::kRecall:  return count_ >= kRecallsRequired;
	case TutorialStep::kPowerUp: return progressTime_ >= kPowerUpTime;
	case TutorialStep::kDefeat:  return count_ >= kEnemiesRequired;
	default:                     return false;
	}
}

} // namespace Shooter
