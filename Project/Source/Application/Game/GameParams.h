#pragma once
#include <string>
#include <vector>

namespace Engine { class JsonValue; }

// 遊びながら調整する数値（JSON に保存して、次に起動したときも使う）。
// ここに書いた値は、JSON がない・JSON に書かれていない項目の、既定値になる。
// 調整しない固定の値（大きさの基準・画面の配置・プールの容量など）は、ShooterConfig.h に置く。
// 単位は、長さが「ワールドの1単位」、時間が「秒」。
namespace Shooter {

/// <summary>
/// アリーナ（壁で囲まれた戦場）の広さ
/// </summary>
struct ArenaParams {
	float halfWidth = 20.0f; //!< X方向の、中心から壁の内側までの長さ
	float halfDepth = 14.0f; //!< Z方向の、中心から壁の内側までの長さ
};

/// <summary>
/// 自機
/// </summary>
struct PlayerParams {
	float speed = 7.0f;            //!< 最高速度
	float acceleration = 60.0f;    //!< 加速（1秒あたりの速度の変化）
	float deceleration = 80.0f;    //!< 減速（入力をやめたとき。加速より強く、止まりやすくする）
	float turnSpeed = 14.0f;       //!< 向きを変える速さ（ラジアン/秒）
	int maxHp = 5;                 //!< 残機（ハートの数。次のプレイから効く）
	float invulnerableTime = 1.0f; //!< 被弾したあとの無敵時間
};

/// <summary>
/// 射撃と跳弾
/// </summary>
struct ShotParams {
	float fireInterval = 0.12f;   //!< 連射の間隔
	float bulletSpeed = 26.0f;    //!< 弾の速さ
	float bulletLifetime = 1.5f;  //!< 弾が飛び続ける時間。跳ね返るたびに、この長さに戻る。尽きたら、その場で止まって回収待ちになる
	float bulletRadius = 0.15f;   //!< 跳ね返る前の弾の半径
	int damage = 1;               //!< 跳ね返る前の弾の威力
	int maxBullets = 3;           //!< 同時に飛んでいられる弾の数（自機の受け口に並ぶ玉の数）。飛んでいる弾がこの数に達している間は、撃てない
	int maxBounces = 4;           //!< 跳ね返れる回数。使い切った弾は、次に壁へ当たると、その場で止まって回収待ちになる
	float radiusPerBounce = 0.1f; //!< 跳ね返るたびに増える半径
	int damagePerBounce = 1;      //!< 跳ね返るたびに増える威力
	int pierceAfterBounces = 0;   //!< この回数以上跳ね返った弾は、敵を貫通する（0 なら最初から。maxBounces より大きければ、貫通しない）
	float speedPerBounce = 4.0f;  //!< 跳ね返るたびに増える速さ（26 → 30 → 34 → 38 → 42）
	float recallSpeed = 36.0f;    //!< 呼び戻した弾が、自機へ戻る速さ（壁を通り抜けて、まっすぐ戻る）
};

/// <summary>
/// 敵（フェーズごとの強さは、PhaseParams で上乗せする）
/// </summary>
struct EnemyParams {
	float speed = 3.5f;             //!< 追いかける速さ（自機より遅く、逃げられる）
	float acceleration = 25.0f;     //!< 加速
	float turnSpeed = 10.0f;        //!< 向きを変える速さ（ラジアン/秒）
	int hp = 3;                     //!< 体力
	int contactDamage = 1;          //!< 触れたときに、自機が失う残機の数
	float spawnMinDistance = 14.0f; //!< 出現位置を、自機からこれ以上離す

	// 砲台: その場から動かず、自機を狙って弾を撃つ（弾は、壁で跳ね返る）
	int turretHp = 3;                   //!< 砲台の体力（フェーズの上乗せは、足さない）
	int turretMaxAlive = 3;             //!< 同時に出ている砲台の上限
	float turretSpawnMinDistance = 6.0f; //!< 砲台の出現位置を、自機からこれ以上離す（アリーナの内側に出る）
	float turretFireInterval = 2.5f;    //!< 弾を撃つ間隔
	float turretWindup = 0.6f;          //!< 撃つ前に光って知らせる時間（撃つ間隔より短く）
	float turretShotSpeed = 6.0f;       //!< 弾の速さ
	float turretShotRadius = 0.22f;     //!< 弾の半径
	int turretShotBounces = 1;          //!< 弾が壁で跳ね返る回数（使い切った弾は、次に壁へ当たったときに消える）
	float turretShotLifetime = 6.0f;    //!< 弾の寿命（跳ね返ると、数え直す）
	int turretShotDamage = 1;           //!< 弾に当たったときに、自機が失う残機の数

	// 大型: 大きく・硬く・遅く、自機を追いかける
	int bruteHp = 5;                    //!< 大型の体力（フェーズの上乗せは、足さない）
	float bruteSize = 2.0f;             //!< 大きさの倍率（見た目と当たり判定）
	float bruteSpeedScale = 0.6f;       //!< 速さの倍率（通常の敵の速さに掛ける）
};

/// <summary>
/// フェーズ1つ分。フェーズが進むほど、敵が多く・速く・硬くなるように設定する
/// </summary>
struct PhaseParams {
	float duration = 40.0f;     //!< このフェーズを生き残る時間
	float spawnInterval = 1.0f; //!< 敵が出てくる間隔
	int maxAlive = 15;          //!< 同時に出ている敵の上限
	float speedScale = 1.0f;    //!< 敵の速さの倍率
	int hpBonus = 0;            //!< 敵の体力に足す量（通常の敵だけ）
	float turretChance = 0.0f;  //!< 出てくる敵が、砲台になる割合（0〜1。砲台の上限に達していれば、通常の敵）
	float bruteChance = 0.0f;   //!< 出てくる敵が、大型になる割合（0〜1）
};

/// <summary>
/// ゲームの流れ（フェーズの並び）。最後のフェーズを生き残れば、クリア
/// </summary>
struct PhaseFlowParams {
	float breakTime = 3.0f;           //!< フェーズの合間の、敵が出てこない時間
	std::vector<PhaseParams> phases;  //!< フェーズの並び（1つ以上）
};

/// <summary>
/// 調整する値の全部
/// </summary>
struct GameParams {
	ArenaParams arena;
	PlayerParams player;
	ShotParams shot;
	EnemyParams enemy;
	PhaseFlowParams flow;
};

/// <summary>
/// フェーズの数の上限
/// </summary>
inline constexpr int kMaxPhaseCount = 8;

/// <summary>
/// 既定の値（3つのフェーズを含む）
/// </summary>
[[nodiscard]] GameParams MakeDefaultGameParams();

/// <summary>
/// 既定のフェーズ（i番目。範囲外は、最後のフェーズ）。フェーズを足したときの初期値にも使う
/// </summary>
[[nodiscard]] PhaseParams MakeDefaultPhase(int index);

/// <summary>
/// 値を、遊べる範囲に収める（手で書き換えた JSON や、調整の画面で、極端な値になっても、壊れないように）。
/// 数でない値（NaN など）は、既定値に戻す。フェーズが空なら、既定のフェーズにする
/// </summary>
void SanitizeGameParams(GameParams& params);

/// <summary>
/// JSON の値にする
/// </summary>
[[nodiscard]] Engine::JsonValue GameParamsToJson(const GameParams& params);

/// <summary>
/// JSON の値から読む。書かれていない項目・型が違う項目は、params の今の値のまま（古いファイルでも読める）。
/// "phases" の配列があれば、フェーズの数も、配列に合わせる。読んだあと、範囲に収める
/// </summary>
void GameParamsFromJson(const Engine::JsonValue& json, GameParams& params);

/// <summary>
/// JSON の文字列にする（人が読み書きしやすいよう、字下げする）
/// </summary>
[[nodiscard]] std::string GameParamsToJsonText(const GameParams& params);

/// <summary>
/// JSON の文字列から読む。文字列が JSON として読めない場合は、params を変えずに false を返す
/// </summary>
/// <param name="outError">失敗した理由（不要なら nullptr）</param>
bool GameParamsFromJsonText(const std::string& text, GameParams& params, std::string* outError = nullptr);

/// <summary>
/// ファイルに保存する（フォルダがなければ作る）
/// </summary>
bool SaveGameParamsFile(const std::string& path, const GameParams& params, std::string* outError = nullptr);

/// <summary>
/// ファイルから読む。ファイルがない・読めない場合は、params を変えずに false を返す
/// </summary>
bool LoadGameParamsFile(const std::string& path, GameParams& params, std::string* outError = nullptr);

/// <summary>
/// アプリ全体で使う、今の調整値。起動時にファイルから読み、調整の画面で書き換え、保存する。
/// 各システムは、毎フレーム、ここの値を読むので、書き換えると、すぐに効く
/// </summary>
class GameParamsStore {
public:
	[[nodiscard]] static GameParamsStore& Get();

	GameParamsStore();
	GameParamsStore(const GameParamsStore&) = delete;
	GameParamsStore& operator=(const GameParamsStore&) = delete;

	[[nodiscard]] const GameParams& Current() const { return params_; }

	/// <summary>
	/// 書き換える（書き換えたあとは、Sanitize を呼んで、範囲に収める）
	/// </summary>
	[[nodiscard]] GameParams& Edit() { return params_; }
	void Sanitize() { SanitizeGameParams(params_); }

	/// <summary>
	/// ファイルから読む。読めなければ、今の値のまま（最初は既定値）
	/// </summary>
	bool Load(const std::string& path);

	/// <summary>
	/// ファイルへ保存する
	/// </summary>
	bool Save(const std::string& path);

	/// <summary>
	/// 既定の値に戻す（ファイルは変えない）
	/// </summary>
	void ResetToDefaults() { params_ = MakeDefaultGameParams(); }

	/// <summary>
	/// 直近の読み込み・保存の結果（調整の画面に出す。成功なら空）
	/// </summary>
	[[nodiscard]] const std::string& GetLastError() const { return lastError_; }

private:
	GameParams params_;
	std::string lastError_;
};

} // namespace Shooter
