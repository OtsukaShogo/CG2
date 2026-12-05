#pragma once

namespace Shooter {

/// <summary>
/// チュートリアルの段階（上から順に進む）
/// </summary>
enum class TutorialStep {
	kMove,    //!< 移動（合わせて2秒、動かす）
	kFire,    //!< 射撃（2発、撃つ）
	kRecall,  //!< 回収（1回、呼び戻す）
	kPowerUp, //!< 反射で強化（説明だけ。2秒、見せる）
	kDefeat,  //!< 動かない敵を、3体倒す
	kDone,    //!< すべて終えた
};

/// <summary>
/// 説明を出す段階の数（kDone は含まない）
/// </summary>
inline constexpr int kTutorialStepCount = 5;

/// <summary>
/// 1フレーム分の、プレイヤーの行動
/// </summary>
struct TutorialInput {
	bool moving = false;     //!< 移動の操作をしているか
	int shotsFired = 0;      //!< 撃った弾の数
	int recalls = 0;         //!< 弾を呼び戻した回数
	int enemiesDefeated = 0; //!< 倒した敵の数
};

/// <summary>
/// 1回の更新で、起きた区切り
/// </summary>
struct TutorialUpdateResult {
	bool stepCompleted = false; //!< 今の段階の条件を、満たした（このあと、少し間をおいて、次の段階へ）
	bool stepStarted = false;   //!< 次の段階が始まった（GetStep で、どの段階かを見る）
	bool finished = false;      //!< すべての段階を終えた
};

/// <summary>
/// チュートリアルの進行。段階ごとの条件（移動した時間・撃った数・回収した数・倒した数・経った時間）を満たしたら、
/// 少し間をおいて（達成を見せる時間）、次の段階へ進む。行動と時間だけで決まるので、単体テストできる
/// </summary>
class TutorialDirector {
public:
	static constexpr float kMoveTime = 2.0f;     //!< 移動の段階: 合わせて、この時間動かす
	static constexpr int kShotsRequired = 2;     //!< 射撃の段階: この数、撃つ
	static constexpr int kRecallsRequired = 1;   //!< 回収の段階: この回数、呼び戻す
	static constexpr float kPowerUpTime = 2.0f;  //!< 反射で強化の段階: この時間、見せる
	static constexpr int kEnemiesRequired = 3;   //!< 敵を倒す段階: この数、倒す（出す敵の数）
	static constexpr float kStepGap = 1.0f;      //!< 条件を満たしてから、次の段階へ進むまでの時間

	/// <summary>
	/// 最初の段階（移動）から始める
	/// </summary>
	void Start();

	/// <summary>
	/// 時間と行動を進める。条件を満たして待っている間の行動は、数えない
	/// </summary>
	TutorialUpdateResult Update(float deltaTime, const TutorialInput& input);

	/// <summary>
	/// 今の段階の条件を、すぐに満たしたことにする（確認用）。待っている間・終えたあとは、何もしない
	/// </summary>
	TutorialUpdateResult CompleteStep();

	[[nodiscard]] TutorialStep GetStep() const { return step_; }

	/// <summary>
	/// その段階の条件を満たしたとき、達成を知らせるか（「OK!」・音・光）。
	/// 操作を試す段階だけ知らせ、説明を見せるだけの段階（反射で強化）は、知らせずに次へ進む
	/// </summary>
	[[nodiscard]] static bool ShowsAchievement(TutorialStep step) { return step != TutorialStep::kPowerUp && step != TutorialStep::kDone; }

	/// <summary>
	/// 今の段階の番号（0から。終えたあとは kTutorialStepCount）
	/// </summary>
	[[nodiscard]] int GetStepIndex() const { return static_cast<int>(step_); }

	[[nodiscard]] bool IsFinished() const { return step_ == TutorialStep::kDone; }

	/// <summary>
	/// 弾を撃てるか。移動の段階（達成して、次を待っている間も含む）では、移動だけに集中できるよう、撃てない
	/// </summary>
	[[nodiscard]] bool CanFire() const { return step_ != TutorialStep::kMove; }

	/// <summary>
	/// 今の段階の条件を満たして、次の段階を待っているか
	/// </summary>
	[[nodiscard]] bool IsStepCompleted() const { return completed_; }

	/// <summary>
	/// 今の段階が始まってからの時間
	/// </summary>
	[[nodiscard]] float GetStepElapsed() const { return elapsed_; }

	/// <summary>
	/// 条件を満たしてからの時間（満たしていなければ 0）
	/// </summary>
	[[nodiscard]] float GetCompletedElapsed() const { return completedElapsed_; }

	/// <summary>
	/// 今の段階の進み具合（0〜1）。条件を満たしたら 1
	/// </summary>
	[[nodiscard]] float GetProgress() const;

private:
	/// <summary>
	/// 今の段階の条件を、満たしたか
	/// </summary>
	[[nodiscard]] bool IsGoalReached() const;

	TutorialStep step_ = TutorialStep::kMove;
	float elapsed_ = 0.0f;          // 段階が始まってからの時間
	float completedElapsed_ = 0.0f; // 条件を満たしてからの時間
	bool completed_ = false;
	float progressTime_ = 0.0f;     // 時間で進む段階の、進んだ時間（移動は、動かしている間だけ進む）
	int count_ = 0;                 // 数で進む段階の、数えた数
};

} // namespace Shooter
