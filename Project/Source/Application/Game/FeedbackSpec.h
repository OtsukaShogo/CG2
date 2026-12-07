#pragma once
#include "AudioTable.h"
#include "FeedbackEvent.h"
#include "../../Engine/3D/ParticleEffectMath.h"

namespace Shooter {

/// <summary>
/// 演出（パーティクル）の種類
/// </summary>
enum class EffectId {
	kNone,
	kMuzzleFlash,  //!< 銃口の閃光
	kBulletTrail,  //!< 弾の軌跡
	kBulletGlow,   //!< 弾の周りの光（加算で重ねて、ネオンのように光って見せる）
	kBulletImpact, //!< 壁に当たった火花
	kBounceSpark,  //!< 壁で跳ね返った火花（段階が上がるほど、大きく、赤くなる）
	kRecallSpark,  //!< 弾を呼び戻した瞬間の光（自機の向きへ、跳弾の色で散る）
	kCatchFlash,   //!< 弾を受け止めた光（自機の周りに、小さく広がる）
	kStopPuff,     //!< 弾が止まった（その場で、跳弾の色の光が、ふわっと広がる）
	kEnemyHit,     //!< 敵に当たった火花
	kEnemyKill,    //!< 敵を倒した爆発
	kPlayerHit,    //!< 自機の被弾
	kPlayerDeath,  //!< 自機が倒れた爆発
	kPhaseClear,   //!< フェーズを生き残った（自機の周りに、金色の光が大きく広がる）
	kEnemyMuzzle,  //!< 砲台が撃った閃光（橙）
	kEnemyShotSpark, //!< 砲台の弾が、壁で跳ね返った火花（赤みの橙）
	kEnemyShotPuff,  //!< 砲台の弾が消えた（その場で、橙の光が小さく広がる）
};

/// <summary>
/// 出来事1件に対して、鳴らす効果音と、出す演出
/// </summary>
struct FeedbackSpec {
	SeId se = SeId::kNone;
	EffectId effect = EffectId::kNone;
};

/// <summary>
/// 出来事の種類から、効果音と演出を決める（対応表）
/// </summary>
[[nodiscard]] FeedbackSpec GetFeedbackSpec(FeedbackType type);

/// <summary>
/// 演出の設定（粒の数・速さ・色・寿命など）を作る。
/// direction は、向きを持つ演出（銃口の閃光・壁の火花・跳ね返りの火花・敵の火花）で使い、飛び散る中心の向きになる。
/// 向きを持たない演出（爆発・被弾）では、使わない。kNone なら、粒の数が 0 の設定を返す。
/// level は、跳弾の段階（FeedbackEvent::level）。弾の軌跡・跳ね返りの火花・敵の火花が、段階に応じて、大きく・跳弾の色になる。
/// それ以外の演出では、使わない
/// </summary>
[[nodiscard]] Engine::EffectBurst MakeBurst(EffectId id, const Engine::Vector3& direction, int level = 0);

/// <summary>
/// 跳弾の段階ごとの色（弾の見た目と、軌跡・火花の色に使う）。
/// 0回: 黄、1回: 橙、2回: 赤、3回: 紅紫、4回以上: 紫。負の値は 0 として扱う
/// </summary>
[[nodiscard]] Engine::Vector4 GetRicochetColor(int bounces);

} // namespace Shooter
