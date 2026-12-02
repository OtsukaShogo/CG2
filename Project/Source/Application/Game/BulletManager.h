#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include "FeedbackEvent.h"
#include "ShootingMath.h"
#include "../../Engine/Containers/ObjectPool.h"
#include "../../Engine/Graphics/AssetFactory.h"
#include "../../Engine/Math/Matrix4x4.h"

namespace Engine { class DebugDraw; }

namespace Shooter {

class EnemyManager;

/// <summary>
/// 自機の弾をまとめて管理する。弾はプールで使い回すので、撃つたびにモデルを作り直さない
/// </summary>
class BulletManager {
public:
	/// <summary>
	/// 弾のプール（容量ぶんのモデルを、最初に1度だけ作る）を用意する
	/// </summary>
	void Initialize(Engine::AssetFactory* assetFactory, size_t capacity);

	/// <summary>
	/// 弾を1発撃つ。プールが満杯のときは、最も古い弾を消して、再利用する
	/// </summary>
	/// <param name="position">弾が出る位置</param>
	/// <param name="direction">撃つ向き（長さ1）</param>
	/// <param name="feedback">演出・効果音のきっかけ（銃口の閃光・発射音）を入れる先</param>
	void Fire(const Engine::Vector3& position, const Engine::Vector3& direction, FeedbackQueue& feedback);

	/// <summary>
	/// すべての弾を進める。弾は壁で跳ね返り、跳ね返るたびに、強く・大きくなる。
	/// 敵に当たった弾、跳ね返りを使い切って壁に当たった弾、寿命の尽きた弾は、プールへ返却する。
	/// 敵への命中は、そのフレームに飛んだ区間（跳ね返るたびに分かれる）を、前から順に線分で調べるので、
	/// 速い弾が敵をすり抜けず、跳ね返った直後の敵にも当たる（壁の向こうの敵には当たらない）
	/// </summary>
	/// 弾の軌跡・跳ね返り・壁への着弾・敵への命中・撃破を、feedback に入れる
	void Update(float deltaTime, const std::array<Engine::AABB, 4>& walls, EnemyManager& enemies, FeedbackQueue& feedback);

	/// <summary>
	/// 飛んでいる弾を描画する
	/// </summary>
	void Draw(const Engine::Matrix4x4& viewProjection);

	/// <summary>
	/// 弾の判定（球）を、デバッグ表示に追加する
	/// </summary>
	void DrawDebug(Engine::DebugDraw& debugDraw) const;

	/// <summary>
	/// すべての弾を消す（シーンのやり直し時など）
	/// </summary>
	void Clear();

	/// <summary>
	/// 飛んでいる弾の数
	/// </summary>
	[[nodiscard]] size_t GetActiveCount() const { return pool_ ? pool_->GetActiveCount() : 0; }

	/// <summary>
	/// 弾が跳ね返れる回数を変える（調整用。最初は Config::kBulletMaxBounces。負の値は 0 にする）。
	/// 飛んでいる弾にも、すぐに効く
	/// </summary>
	void SetMaxBounces(int maxBounces);
	[[nodiscard]] int GetMaxBounces() const { return ricochet_.maxBounces; }

private:
	struct Bullet {
		std::unique_ptr<Engine::Model> model;
		BulletState state;
		float trailTimer = 0.0f;    // 軌跡を出してからの時間
		int shownBounces = -1;      // 見た目（大きさ・色）を合わせた、跳ね返りの回数（-1 は、まだ合わせていない）
	};

	/// <summary>
	/// モデルの位置と、跳弾の段階に応じた大きさ・色を、弾の状態に合わせる
	/// </summary>
	void SyncModel(Bullet& bullet) const;

	std::unique_ptr<Engine::ObjectPool<Bullet>> pool_;
	RicochetParams ricochet_; // 跳弾の決まり（Initialize で、Config の値を入れる）
};

} // namespace Shooter
