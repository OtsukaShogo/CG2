#pragma once
#include <string>

namespace Shooter {

/// <summary>
/// 効果音の種類
/// </summary>
enum class SeId {
	kNone,       //!< 鳴らさない
	kShot,       //!< 弾を撃つ
	kPlayerHit,  //!< 自機の被弾
	kEnemyHit,   //!< 敵の被弾
	kEnemyKill,  //!< 敵の撃破
	kConfirm,    //!< 決定
	kBounce,     //!< 弾が壁で跳ね返る
	kPhaseClear, //!< フェーズを生き残った
	kCursor,     //!< メニューのカーソルを動かす
	kRecall,     //!< 弾を呼び戻す
	kCatch,      //!< 呼び戻した弾を受け止める
	kBulletStop, //!< 弾が止まって、回収待ちになる
	kEnemyShot,  //!< 砲台が弾を撃つ
	kEnemyShotBounce, //!< 砲台の弾が、壁で跳ね返る
	kTurretCharge,    //!< 砲台が、撃つ前の溜めを始める（撃つ合図）
	kCount,
};

/// <summary>
/// BGM の種類（画面ごとに切り替える）
/// </summary>
enum class BgmId {
	kTitle,    //!< タイトル
	kTutorial, //!< チュートリアル
	kGame,     //!< ゲーム本体
	kClear,    //!< クリアの画面
	kGameOver, //!< ゲームオーバーの画面
	kCount,
};

// 音のファイル・音量・鳴らす間隔の表。差し替えるときは、AudioTable.cpp の表だけを書き換える。

/// <summary>
/// 効果音のファイルのパス（kNone・kCount は空）
/// </summary>
[[nodiscard]] const char* GetSePath(SeId id);

/// <summary>
/// 効果音の音量（0〜1）
/// </summary>
[[nodiscard]] float GetSeVolume(SeId id);

/// <summary>
/// 同じ効果音を、続けて鳴らす最小の間隔（秒）。連射の弾などで、同じ音が、重なりすぎないようにする
/// </summary>
[[nodiscard]] float GetSeMinInterval(SeId id);

/// <summary>
/// BGM のファイルのパス（kCount は空）
/// </summary>
[[nodiscard]] const char* GetBgmPath(BgmId id);

/// <summary>
/// BGM の音量（0〜1）
/// </summary>
[[nodiscard]] float GetBgmVolume(BgmId id);

// 鳴らす間隔の間引き（SoundThrottle）と、BGM の切り替えの判断（DecideBgmTransition）は、エンジン（Audio/SoundThrottle.h）にある

} // namespace Shooter
