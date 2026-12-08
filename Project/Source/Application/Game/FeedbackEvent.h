#pragma once
#include <cstddef>
#include <vector>
#include "../../Engine/Math/Vector3.h"

namespace Shooter {

/// <summary>
/// ゲーム中に起きた、演出（パーティクル）や効果音のきっかけになる出来事
/// </summary>
enum class FeedbackType {
	kBulletFired,   //!< 弾を撃った（位置 = 銃口、向き = 撃つ向き）
	kBulletTrail,   //!< 飛んでいる弾の軌跡（位置 = 弾の位置、向き = 進む向き）
	kBulletGlow,    //!< 弾の周りの光（毎フレーム。位置 = 弾の位置、段階 = 跳ね返った回数、大きさ = 弾の半径）
	kBulletHitWall, //!< 弾が壁に当たって消えた（位置 = 当たった点、向き = 壁の面の向き）
	kBulletBounced, //!< 弾が壁で跳ね返った（位置 = 当たった点、向き = 壁の面の向き、段階 = 跳ね返ったあとの回数）
	kBulletRecalled, //!< 弾を呼び戻した（位置 = 弾の位置、向き = 自機へ向かう向き、段階 = 跳ね返った回数）
	kBulletCaught,  //!< 呼び戻した弾を、自機が受け止めた（位置 = 自機の胸の位置、段階 = 跳ね返った回数）
	kBulletStopped, //!< 弾が速さを失って、回収待ちになった（位置 = 弾の位置、段階 = 跳ね返った回数）
	kEnemyHit,      //!< 弾が敵に当たった（位置 = 当たった点、向き = 弾の進む向き）
	kEnemyKilled,   //!< 敵を倒した（位置 = 敵の胸の位置）
	kPlayerHit,     //!< 自機がダメージを受けた（位置 = 自機の胸の位置）
	kPlayerDied,    //!< 自機が倒れた（位置 = 自機の胸の位置）
	kPhaseCleared,  //!< フェーズを生き残った（位置 = 自機の胸の位置。段階 = 生き残ったフェーズの数。最後のフェーズなら、クリア）
	kEnemyFired,       //!< 砲台が弾を撃った（位置 = 砲口、向き = 撃つ向き）
	kEnemyShotBounced, //!< 砲台の弾が、壁で跳ね返った（位置 = 当たった点、向き = 壁の面の向き）
	kEnemyShotVanished, //!< 砲台の弾が消えた（壁・寿命・フェーズの終わり。位置 = 弾の位置、向き = 壁の面の向き。壁でなければ 0）
	kEnemyCharging,     //!< 砲台が、撃つ前の溜めを始めた（位置 = 砲台の位置）
};

/// <summary>
/// 出来事1件分
/// </summary>
struct FeedbackEvent {
	FeedbackType type = FeedbackType::kBulletFired;
	Engine::Vector3 position = { 0.0f, 0.0f, 0.0f };
	Engine::Vector3 direction = { 0.0f, 0.0f, 0.0f }; //!< 出来事ごとの意味は、FeedbackType のコメントのとおり（使わないなら 0）
	int level = 0; //!< 演出の強さの段階（跳弾の回数など。大きいほど派手になる。使わない出来事は 0）
	float scale = 1.0f; //!< 粒の大きさに掛ける倍率（弾の周りの光は、弾の半径。使わない出来事は 1）
};

/// <summary>
/// 1フレームのあいだに起きた出来事を、貯めておく入れ物。
/// 弾・敵・自機の側は、出来事を入れるだけにして、演出と効果音は、まとめて、あとで処理する（それぞれの処理を、直接つながない）。
/// 1フレームに入れられる数には上限があり、超えた分は捨てる（演出が、処理を重くしないように）
/// </summary>
class FeedbackQueue {
public:
	static constexpr size_t kMaxEventsPerFrame = 1024;

	/// <summary>
	/// 出来事を入れる。上限を超えている場合は、何もしない
	/// </summary>
	/// <param name="level">演出の強さの段階（FeedbackEvent::level。使わない出来事は省略）</param>
	/// <param name="scale">粒の大きさの倍率（FeedbackEvent::scale。使わない出来事は省略）</param>
	/// <returns>入れられたか</returns>
	bool Push(FeedbackType type, const Engine::Vector3& position, const Engine::Vector3& direction = { 0.0f, 0.0f, 0.0f }, int level = 0, float scale = 1.0f);

	[[nodiscard]] const std::vector<FeedbackEvent>& GetEvents() const { return events_; }

	/// <summary>
	/// 溜まった出来事を、すべて消す（処理したあとに呼ぶ）
	/// </summary>
	void Clear() { events_.clear(); }

private:
	std::vector<FeedbackEvent> events_;
};

} // namespace Shooter
