#pragma once
#include "3D/ParticleTemplate.h"
#include "Math/Vector3.h"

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
/// 演出の、向き（出来事の direction）の使い方
/// </summary>
enum class EffectDirection {
	kNone,    //!< 使わない（全方向など、テンプレートのまま）
	kForward, //!< 出来事の向きへ飛ばす（銃口の閃光・壁の火花など）
	kReverse, //!< 出来事の逆向きへ飛ばす（敵の火花: 弾が来た側へ跳ね返る）
};

/// <summary>
/// 演出1種類分のテンプレート（跳弾の段階が 0 のときの出し方と、向きの使い方）。
/// 出し方は、エンジンの標準テンプレート（ParticleTemplates）を土台にして作ってある
/// </summary>
struct EffectTemplate {
	Engine::EmitSettings emit;
	EffectDirection direction = EffectDirection::kNone;
};

/// <summary>
/// 演出用パーティクルグループの見た目（すべての演出で共有して、DrawCall を1回にする。丸いぼかし・加算・最大2048個）
/// </summary>
[[nodiscard]] Engine::ParticleAppearance GetEffectAppearance();

/// <summary>
/// 演出のテンプレート（跳弾の段階 0）を取得する。kNone は、粒の数が 0
/// </summary>
[[nodiscard]] const EffectTemplate& GetEffectTemplate(EffectId id);

/// <summary>
/// 跳弾の段階による変化を、出し方に加える（段階 0 の出し方に対して、段階ぶん大きく・多く・跳弾の色にする）。
/// 段階で変わる演出（弾の軌跡・弾の光・跳ね返りの火花・呼び戻し・受け止め・停止・敵の火花）だけが変わり、それ以外は何もしない
/// </summary>
void ApplyRicochetLevel(EffectId id, int level, Engine::EmitSettings& settings);

/// <summary>
/// 演出の設定（粒の数・速さ・色・寿命など）を作る（テンプレートをコピーし、向きと跳弾の段階を加える）。
/// direction は、向きを持つ演出（銃口の閃光・壁の火花・跳ね返りの火花・敵の火花）で使い、飛び散る中心の向きになる。
/// 向きを持たない演出（爆発・被弾）では、使わない。kNone なら、粒の数が 0 の設定を返す。
/// level は、跳弾の段階（FeedbackEvent::level）。弾の軌跡・跳ね返りの火花・敵の火花が、段階に応じて、大きく・跳弾の色になる。
/// それ以外の演出では、使わない
/// </summary>
[[nodiscard]] Engine::EmitSettings MakeBurst(EffectId id, const Engine::Vector3& direction, int level = 0);

} // namespace Shooter
