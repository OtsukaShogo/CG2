#pragma once

namespace Shooter {

/// <summary>
/// 1回のプレイの結果
/// </summary>
struct GameResult {
	int kills = 0;              //!< 倒した敵の数
	float survivalTime = 0.0f;  //!< 生き延びた時間（秒）
	bool cleared = false;       //!< 最後のフェーズまで生き残ったか（ゲームクリア）
	int phasesCleared = 0;      //!< 生き残ったフェーズの数
	int phaseCount = 0;         //!< フェーズの総数（結果の画面で、いくつ中いくつ越えたかを出す）
};

/// <summary>
/// a が b より良い記録か。クリアしたもの → 越えたフェーズが多いもの → 撃破数が多いもの → 生存時間が長いもの、の順に比べる
/// </summary>
[[nodiscard]] bool IsBetterResult(const GameResult& a, const GameResult& b);

/// <summary>
/// シーンをまたいで残る、ゲーム全体の記録（直近の結果と、ベスト）。
/// シーンの作り直しでは消えないので、ゲームシーンで結果を書き込み、ゲームオーバーのシーンで読む。
/// ファイルへは保存しない（アプリを終了すると消える）
/// </summary>
class GameSession {
public:
	/// <summary>
	/// アプリ全体で共有する記録を取得する
	/// </summary>
	[[nodiscard]] static GameSession& Get();

	// テストで単体の記録を作れるよう、生成は公開しておく（ゲーム中は Get() の1つだけを使う）
	GameSession() = default;

	// コピー禁止（auto s = GameSession::Get(); のようにコピーすると、書き込みが共有の記録に残らないため）
	GameSession(const GameSession&) = delete;
	GameSession& operator=(const GameSession&) = delete;

	/// <summary>
	/// 新しいプレイを始める。直近の結果を消す（ベストは残す）
	/// </summary>
	void BeginPlay();

	/// <summary>
	/// プレイが終わったときの結果を記録する。ベストを更新したら true（比べ方は IsBetterResult）
	/// </summary>
	bool Record(const GameResult& result);

	/// <summary>
	/// 直近の結果
	/// </summary>
	[[nodiscard]] const GameResult& GetLast() const { return last_; }

	/// <summary>
	/// ベストの結果（まだ記録がなければ、すべて0）
	/// </summary>
	[[nodiscard]] const GameResult& GetBest() const { return best_; }

	/// <summary>
	/// 直近の結果が、ベストを更新したものか
	/// </summary>
	[[nodiscard]] bool IsLastNewBest() const { return lastWasNewBest_; }

	/// <summary>
	/// 記録を、すべて消す
	/// </summary>
	void Clear();

private:
	GameResult last_;
	GameResult best_;
	bool hasBest_ = false;
	bool lastWasNewBest_ = false;
};

} // namespace Shooter
