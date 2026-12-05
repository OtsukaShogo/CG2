#include "TestFramework.h"
#include "Source/Application/Game/PhaseDirector.h"

using namespace Shooter;

namespace {

// 10秒・20秒・30秒の3フェーズ、合間2秒
PhaseFlowParams Flow(float breakTime = 2.0f) {
	PhaseFlowParams flow;
	flow.breakTime = breakTime;
	for (float duration : { 10.0f, 20.0f, 30.0f }) {
		PhaseParams phase;
		phase.duration = duration;
		flow.phases.push_back(phase);
	}
	return flow;
}

// 区切りの数を、数えながら進める
struct Counts {
	int ended = 0;
	int started = 0;
	int cleared = 0;
};

Counts Run(PhaseDirector& director, const PhaseFlowParams& flow, float seconds, float deltaTime) {
	Counts counts;
	const int frames = static_cast<int>(seconds / deltaTime + 0.5f);
	for (int i = 0; i < frames; ++i) {
		const PhaseUpdateResult r = director.Update(deltaTime, flow);
		counts.ended += r.phaseEnded ? 1 : 0;
		counts.started += r.phaseStarted ? 1 : 0;
		counts.cleared += r.cleared ? 1 : 0;
	}
	return counts;
}

} // namespace

TEST_CASE(PhaseDirector_StartsInFirstBattle) {
	PhaseDirector director;
	director.Start();
	CHECK(director.IsBattle());
	CHECK(director.GetPhaseIndex() == 0);
	CHECK(director.GetClearedCount() == 0);
	CHECK(director.GetPhaseProgress(Flow()) == 0.0f);
}

TEST_CASE(PhaseDirector_BattleThenBreakThenNextPhase) {
	const PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();

	CHECK(!director.Update(9.0f, flow).phaseEnded);
	CHECK_NEAR(director.GetPhaseProgress(flow), 0.9, 1e-5);

	PhaseUpdateResult r = director.Update(1.5f, flow); // 10秒を越えた: フェーズ1を生き残り、合間へ
	CHECK(r.phaseEnded);
	CHECK(!r.cleared);
	CHECK(!r.phaseStarted);
	CHECK(director.GetStage() == PhaseStage::kBreak);
	CHECK(director.GetClearedCount() == 1);
	CHECK(director.GetPhaseIndex() == 0);         // 合間の間は、終わったフェーズの番号
	CHECK(director.GetPhaseProgress(flow) == 1.0f);
	CHECK_NEAR(director.GetStageElapsed(), 0.5, 1e-5); // 越えた分は、合間の時間に持ち越す

	r = director.Update(1.6f, flow); // 合間(2秒)が終わった: フェーズ2が始まる
	CHECK(r.phaseStarted);
	CHECK(!r.phaseEnded);
	CHECK(director.IsBattle());
	CHECK(director.GetPhaseIndex() == 1);
	CHECK_NEAR(director.GetStageElapsed(), 0.1, 1e-5);
	CHECK(director.GetCurrentPhase(flow).duration == 20.0f);
}

TEST_CASE(PhaseDirector_BattleTimeLeftCountsDownOnlyInBattle) {
	const PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();
	CHECK_NEAR(director.GetBattleTimeLeft(flow), 10.0, 1e-5);
	director.Update(7.5f, flow);
	CHECK_NEAR(director.GetBattleTimeLeft(flow), 2.5, 1e-5);
	director.Update(3.0f, flow); // フェーズ1を越えて、合間へ
	CHECK(director.GetStage() == PhaseStage::kBreak);
	CHECK(director.GetBattleTimeLeft(flow) == 0.0f);
	director.Update(2.0f, flow); // フェーズ2の戦闘（20秒）が、0.5秒進んだところ
	CHECK(director.IsBattle());
	CHECK_NEAR(director.GetBattleTimeLeft(flow), 19.5, 1e-4);
}

TEST_CASE(PhaseDirector_ClearsAfterLastPhase) {
	const PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();
	// 10 + 2 + 20 + 2 + 30 = 64秒で、クリア
	const Counts counts = Run(director, flow, 63.5f, 0.01f);
	CHECK(!director.IsCleared());
	CHECK(director.GetPhaseIndex() == 2);
	CHECK(counts.ended == 2);
	CHECK(counts.started == 2);
	CHECK(counts.cleared == 0);

	const Counts last = Run(director, flow, 1.0f, 0.01f);
	CHECK(director.IsCleared());
	CHECK(last.ended == 1);
	CHECK(last.cleared == 1); // クリアは、1度だけ知らせる
	CHECK(director.GetClearedCount() == 3);

	// クリアしたあとは、何も起きない
	const PhaseUpdateResult after = director.Update(100.0f, flow);
	CHECK(!after.phaseEnded && !after.phaseStarted && !after.cleared);
	CHECK(director.IsCleared());
}

TEST_CASE(PhaseDirector_BigStepCrossesSeveralBoundaries) {
	const PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();
	const PhaseUpdateResult r = director.Update(13.0f, flow); // フェーズ1の終わり(10)と、合間の終わり(12)を越える
	CHECK(r.phaseEnded);
	CHECK(r.phaseStarted);
	CHECK(director.IsBattle());
	CHECK(director.GetPhaseIndex() == 1);
	CHECK_NEAR(director.GetStageElapsed(), 1.0, 1e-5);

	PhaseDirector all;
	all.Start();
	CHECK(all.Update(1000.0f, flow).cleared); // 全部を一度に越えても、クリアになる
	CHECK(all.GetClearedCount() == 3);
}

TEST_CASE(PhaseDirector_ZeroBreakGoesStraightToNextPhase) {
	const PhaseFlowParams flow = Flow(0.0f);
	PhaseDirector director;
	director.Start();
	const PhaseUpdateResult r = director.Update(10.0f, flow);
	CHECK(r.phaseEnded);
	CHECK(r.phaseStarted);
	CHECK(director.GetPhaseIndex() == 1);
}

TEST_CASE(PhaseDirector_SkipBattle) {
	const PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();
	director.Update(3.0f, flow);
	const PhaseUpdateResult r = director.SkipBattle(flow);
	CHECK(r.phaseEnded);
	CHECK(director.GetStage() == PhaseStage::kBreak);
	CHECK(!director.SkipBattle(flow).phaseEnded); // 合間の間は、何もしない
	// 最後のフェーズを飛ばすと、クリア
	director.Update(2.0f, flow);
	director.SkipBattle(flow);
	director.Update(2.0f, flow);
	CHECK(director.GetPhaseIndex() == 2);
	CHECK(director.SkipBattle(flow).cleared);
}

TEST_CASE(PhaseDirector_RestartResets) {
	const PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();
	director.Update(1000.0f, flow);
	director.Start();
	CHECK(director.IsBattle());
	CHECK(director.GetPhaseIndex() == 0);
	CHECK(director.GetClearedCount() == 0);
}

TEST_CASE(PhaseDirector_FollowsEditedSettings) {
	PhaseFlowParams flow = Flow();
	PhaseDirector director;
	director.Start();
	director.Update(5.0f, flow);
	flow.phases[0].duration = 4.0f; // 遊びながら、今のフェーズを短くした
	CHECK(director.Update(0.0f, flow).phaseEnded);

	// 後半のフェーズにいる間に、フェーズを減らしても、壊れない
	PhaseDirector late;
	late.Start();
	late.Update(40.0f, flow); // フェーズ3
	CHECK(late.GetPhaseIndex() == 2);
	flow.phases.resize(1);
	CHECK(late.GetCurrentPhase(flow).duration == 4.0f);
	CHECK(late.Update(1000.0f, flow).cleared);

	PhaseFlowParams empty;
	PhaseDirector none;
	none.Start();
	const PhaseUpdateResult r = none.Update(1.0f, empty); // フェーズがない設定では、何も起きない
	CHECK(!r.phaseEnded && !r.cleared);
	CHECK(none.GetPhaseProgress(empty) == 1.0f);
}
