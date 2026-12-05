#include "TestFramework.h"
#include "Source/Application/Game/TutorialDirector.h"

using namespace Shooter;

namespace {

TutorialInput Moving() {
	TutorialInput input;
	input.moving = true;
	return input;
}

TutorialInput Shots(int count) {
	TutorialInput input;
	input.shotsFired = count;
	return input;
}

TutorialInput Recalls(int count) {
	TutorialInput input;
	input.recalls = count;
	return input;
}

TutorialInput Defeats(int count) {
	TutorialInput input;
	input.enemiesDefeated = count;
	return input;
}

// 条件を満たしたあとの、待ち時間を過ごして、次の段階を始める
TutorialUpdateResult WaitGap(TutorialDirector& director) {
	return director.Update(TutorialDirector::kStepGap + 0.01f, TutorialInput{});
}

} // namespace

TEST_CASE(Tutorial_StartsWithMove) {
	TutorialDirector director;
	director.Start();
	CHECK(director.GetStep() == TutorialStep::kMove);
	CHECK(director.GetStepIndex() == 0);
	CHECK(!director.IsStepCompleted());
	CHECK(!director.IsFinished());
	CHECK(director.GetProgress() == 0.0f);
}

TEST_CASE(Tutorial_MoveCountsOnlyWhileMoving) {
	TutorialDirector director;
	director.Start();
	director.Update(5.0f, TutorialInput{}); // 動かしていない間は、進まない
	CHECK(director.GetProgress() == 0.0f);
	director.Update(1.0f, Moving());
	CHECK_NEAR(director.GetProgress(), 0.5, 1e-5);
	director.Update(0.5f, TutorialInput{});
	CHECK(!director.IsStepCompleted());
	const TutorialUpdateResult r = director.Update(1.0f, Moving()); // 合わせて2秒
	CHECK(r.stepCompleted);
	CHECK(director.IsStepCompleted());
	CHECK(director.GetProgress() == 1.0f);
}

TEST_CASE(Tutorial_WaitsAGapBeforeNextStep) {
	TutorialDirector director;
	director.Start();
	director.Update(2.0f, Moving());
	CHECK(director.IsStepCompleted());
	TutorialUpdateResult r = director.Update(TutorialDirector::kStepGap * 0.5f, Moving());
	CHECK(!r.stepStarted);
	CHECK(director.GetStep() == TutorialStep::kMove);
	CHECK_NEAR(director.GetCompletedElapsed(), TutorialDirector::kStepGap * 0.5f, 1e-5);
	r = director.Update(TutorialDirector::kStepGap * 0.6f, TutorialInput{});
	CHECK(r.stepStarted);
	CHECK(!r.finished);
	CHECK(director.GetStep() == TutorialStep::kFire);
	CHECK(!director.IsStepCompleted());
	CHECK(director.GetStepElapsed() == 0.0f);
	CHECK(director.GetProgress() == 0.0f);
}

TEST_CASE(Tutorial_ActionsDuringGapAreNotCounted) {
	TutorialDirector director;
	director.Start();
	director.Update(2.0f, Moving());
	director.Update(0.1f, Shots(2)); // 移動を終えて、待っている間に撃っても、射撃の段階には数えない
	WaitGap(director);
	CHECK(director.GetStep() == TutorialStep::kFire);
	CHECK(director.GetProgress() == 0.0f);
}

TEST_CASE(Tutorial_RunsAllStepsInOrder) {
	TutorialDirector director;
	director.Start();
	director.Update(2.0f, Moving());
	WaitGap(director);

	CHECK(director.GetStep() == TutorialStep::kFire);
	CHECK(!director.Update(0.1f, Shots(1)).stepCompleted);
	CHECK_NEAR(director.GetProgress(), 0.5, 1e-5);
	CHECK(director.Update(0.1f, Shots(1)).stepCompleted);
	WaitGap(director);

	CHECK(director.GetStep() == TutorialStep::kRecall);
	CHECK(director.Update(0.1f, Recalls(1)).stepCompleted);
	WaitGap(director);

	CHECK(director.GetStep() == TutorialStep::kPowerUp);
	CHECK(!director.Update(1.5f, TutorialInput{}).stepCompleted); // 条件なし: 時間だけで進む
	CHECK(director.Update(0.6f, TutorialInput{}).stepCompleted);
	const TutorialUpdateResult started = WaitGap(director);

	CHECK(started.stepStarted);
	CHECK(director.GetStep() == TutorialStep::kDefeat);
	CHECK(!director.Update(0.1f, Defeats(2)).stepCompleted);
	CHECK_NEAR(director.GetProgress(), 2.0 / 3.0, 1e-5);
	CHECK(director.Update(0.1f, Defeats(1)).stepCompleted);
	const TutorialUpdateResult done = WaitGap(director);
	CHECK(done.finished);
	CHECK(!done.stepStarted);
	CHECK(director.IsFinished());
	CHECK(director.GetStepIndex() == kTutorialStepCount);

	// 終えたあとは、何も起きない
	const TutorialUpdateResult after = director.Update(5.0f, Shots(3));
	CHECK(!after.stepCompleted && !after.stepStarted && !after.finished);
}

TEST_CASE(Tutorial_CannotFireDuringMoveStep) {
	TutorialDirector director;
	director.Start();
	CHECK(!director.CanFire());
	director.Update(2.0f, Moving());
	CHECK(director.IsStepCompleted());
	CHECK(!director.CanFire()); // 達成して、次を待っている間も、まだ撃てない
	WaitGap(director);
	CHECK(director.GetStep() == TutorialStep::kFire);
	CHECK(director.CanFire());
}

TEST_CASE(Tutorial_OnlyActionStepsShowAchievement) {
	CHECK(TutorialDirector::ShowsAchievement(TutorialStep::kMove));
	CHECK(TutorialDirector::ShowsAchievement(TutorialStep::kFire));
	CHECK(TutorialDirector::ShowsAchievement(TutorialStep::kRecall));
	CHECK(!TutorialDirector::ShowsAchievement(TutorialStep::kPowerUp)); // 説明を見せるだけなので、「OK!」は出さない
	CHECK(TutorialDirector::ShowsAchievement(TutorialStep::kDefeat));
}

TEST_CASE(Tutorial_CompleteStepSkipsCurrentGoal) {
	TutorialDirector director;
	director.Start();
	CHECK(director.CompleteStep().stepCompleted);
	CHECK(!director.CompleteStep().stepCompleted); // 待っている間は、何もしない
	WaitGap(director);
	CHECK(director.GetStep() == TutorialStep::kFire);
}
