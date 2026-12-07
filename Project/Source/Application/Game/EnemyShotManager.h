#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include "EnemyManager.h"
#include "FeedbackEvent.h"
#include "GameParams.h"
#include "ShootingMath.h"
#include "../../Engine/Containers/ObjectPool.h"
#include "../../Engine/Graphics/AssetFactory.h"
#include "../../Engine/Math/AABB.h"
#include "../../Engine/Math/Matrix4x4.h"

namespace Engine { class DebugDraw; }

namespace Shooter {

/// <summary>
/// 砲台が撃つ弾をまとめて管理する。弾は、撃った向きにまっすぐ飛び、壁で決まった回数だけ跳ね返る
/// （回数を使い切った弾は、次に壁へ当たったときに消える）。自機に当たったら消える。
/// 敵どうし・自機の弾には当たらない。見た目は、橙に光る球（跳ね返ると、赤くなる）
/// </summary>
class EnemyShotManager {
public:
	/// <summary>
	/// 弾のプール（容量ぶんのモデルを、最初に1度だけ作る）を用意する
	/// </summary>
	/// <param name="params">調整値（速さ・半径・跳ね返る回数など）。毎フレーム読む</param>
	void Initialize(Engine::AssetFactory* assetFactory, size_t capacity, const GameParams* params);

	/// <summary>
	/// 弾を1発撃つ。プールが満杯なら、何もしない
	/// </summary>
	void Fire(const EnemyShotRequest& request, FeedbackQueue& feedback);

	/// <summary>
	/// 弾を進める（壁での跳ね返り・消える・自機との当たり）
	/// </summary>
	/// <param name="playerCapsule">自機の当たり判定</param>
	/// <param name="playerHittable">自機に当てるか（倒れている・無敵の間は false。弾は、自機をすり抜ける）</param>
	/// <returns>自機に当たった弾があったか（当たった弾は、消える）</returns>
	bool Update(float deltaTime, const std::array<Engine::AABB, 4>& walls, const Engine::Capsule& playerCapsule, bool playerHittable, FeedbackQueue& feedback);

	void Draw(const Engine::Matrix4x4& viewProjection);

	/// <summary>
	/// 弾の判定（球）を、デバッグ表示に追加する
	/// </summary>
	void DrawDebug(Engine::DebugDraw& debugDraw) const;

	/// <summary>
	/// すべての弾を、光って消えるようにして消す（フェーズを生き残ったとき）
	/// </summary>
	void DestroyAll(FeedbackQueue& feedback);

	/// <summary>
	/// すべての弾を消す
	/// </summary>
	void Clear();

	[[nodiscard]] size_t GetActiveCount() const { return pool_ ? pool_->GetActiveCount() : 0; }

private:
	struct Shot {
		std::unique_ptr<Engine::Model> model;
		BulletState state;
	};

	/// <summary>
	/// 今の調整値から、跳ね返りの設定を作る（大きさ・速さは、跳ね返っても変わらない）
	/// </summary>
	[[nodiscard]] RicochetParams GetRicochet() const;

	/// <summary>
	/// モデルの位置・大きさ・色を、弾の状態に合わせる
	/// </summary>
	void SyncModel(Shot& shot) const;

	const GameParams* params_ = nullptr;
	std::unique_ptr<Engine::ObjectPool<Shot>> pool_;
	float time_ = 0.0f; // 弾の明滅に使う時間
};

} // namespace Shooter
