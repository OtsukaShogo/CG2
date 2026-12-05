#pragma once
#include "GameParams.h"

namespace Shooter {

/// <summary>
/// フェーズの段階
/// </summary>
enum class PhaseStage {
	kBattle,  //!< 戦闘中（敵が出てくる。時間いっぱい生き残れば、フェーズを越える）
	kBreak,   //!< フェーズの合間（敵は出てこない。時間が経つと、次のフェーズが始まる）
	kCleared, //!< 最後のフェーズを生き残った（クリア）
};

/// <summary>
/// 1回の更新で、起きた区切り
/// </summary>
struct PhaseUpdateResult {
	bool phaseEnded = false;   //!< フェーズを生き残った（最後のフェーズなら、cleared も true になる）
	bool phaseStarted = false; //!< 次のフェーズが始まった
	bool cleared = false;      //!< 最後のフェーズを生き残った（クリア）
};

/// <summary>
/// フェーズの進行（戦闘 → 合間 → 次のフェーズの戦闘 → … → クリア）を管理する。
/// 時間とフェーズの設定（PhaseFlowParams）だけで決まるので、単体テストできる。
/// 設定は、毎回の更新で受け取るので、遊びながら、時間を書き換えても、すぐに効く
/// </summary>
class PhaseDirector {
public:
	/// <summary>
	/// 最初のフェーズの戦闘から始める
	/// </summary>
	void Start();

	/// <summary>
	/// 時間を進める。大きく進んだ場合は、複数の区切りを、まとめて越える
	/// </summary>
	PhaseUpdateResult Update(float deltaTime, const PhaseFlowParams& flow);

	/// <summary>
	/// 今のフェーズの戦闘を、すぐに終わらせる（調整・確認用）。戦闘中でなければ、何もしない
	/// </summary>
	PhaseUpdateResult SkipBattle(const PhaseFlowParams& flow);

	[[nodiscard]] PhaseStage GetStage() const { return stage_; }
	[[nodiscard]] bool IsBattle() const { return stage_ == PhaseStage::kBattle; }
	[[nodiscard]] bool IsCleared() const { return stage_ == PhaseStage::kCleared; }

	/// <summary>
	/// 今のフェーズの番号（0から）。合間の間は、終わったフェーズの番号
	/// </summary>
	[[nodiscard]] int GetPhaseIndex() const { return phaseIndex_; }

	/// <summary>
	/// 生き残ったフェーズの数
	/// </summary>
	[[nodiscard]] int GetClearedCount() const { return clearedCount_; }

	/// <summary>
	/// 今の段階に入ってからの時間
	/// </summary>
	[[nodiscard]] float GetStageElapsed() const { return elapsed_; }

	/// <summary>
	/// 今のフェーズの進み具合（0〜1）。合間・クリアのあとは 1
	/// </summary>
	[[nodiscard]] float GetPhaseProgress(const PhaseFlowParams& flow) const;

	/// <summary>
	/// 今のフェーズの戦闘が終わるまでの、残り時間（秒）。戦闘中でなければ 0
	/// </summary>
	[[nodiscard]] float GetBattleTimeLeft(const PhaseFlowParams& flow) const;

	/// <summary>
	/// 今のフェーズの設定（番号が、設定のフェーズの数を超えていれば、最後のフェーズ）。flow.phases は空でないこと
	/// </summary>
	[[nodiscard]] const PhaseParams& GetCurrentPhase(const PhaseFlowParams& flow) const;

private:
	PhaseStage stage_ = PhaseStage::kBattle;
	int phaseIndex_ = 0;
	int clearedCount_ = 0;
	float elapsed_ = 0.0f;
};

} // namespace Shooter
