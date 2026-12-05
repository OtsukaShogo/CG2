#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include "FeedbackEvent.h"
#include "GameParams.h"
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
	/// <param name="params">調整値（弾の速さ・跳弾など）。毎フレーム読むので、書き換えると、飛んでいる弾にも、すぐに効く。
	/// 弾より長く残るもの（GameParamsStore の値）を渡す</param>
	void Initialize(Engine::AssetFactory* assetFactory, size_t capacity, const GameParams* params);

	/// <summary>
	/// 弾を1発撃つ。飛んでいる弾が、同時に飛べる数（調整値の maxBullets）に達していれば、撃たない
	/// </summary>
	/// <param name="position">弾が出る位置</param>
	/// <param name="direction">撃つ向き（長さ1）</param>
	/// <param name="feedback">演出・効果音のきっかけ（銃口の閃光・発射音）を入れる先</param>
	/// <returns>撃てたら true</returns>
	bool Fire(const Engine::Vector3& position, const Engine::Vector3& direction, FeedbackQueue& feedback);

	/// <summary>
	/// あと何発撃てるか（同時に飛べる数 − 飛んでいる弾の数。戻ってくる途中の弾も、飛んでいる数に入る）
	/// </summary>
	[[nodiscard]] int GetAvailableShots() const;

	/// <summary>
	/// 飛んでいる弾・止まっている弾を、すべて呼び戻す。呼び戻した弾は、壁を通り抜けて、自機へまっすぐ戻り、戻り道の敵にも当たる
	/// （止まっていた弾も、当たり判定が戻る。威力は、止まる前のまま）。
	/// 自機に届いたら、受け止めて消える（また撃てるようになる）
	/// </summary>
	/// <param name="target">戻る先（自機の、弾の高さの位置）。呼び戻した瞬間の光の向きに使う</param>
	/// <returns>呼び戻した弾の数（すでに戻ってくる途中の弾は、数えない）</returns>
	int Recall(const Engine::Vector3& target, FeedbackQueue& feedback);

	/// <summary>
	/// 呼び戻していない弾（外へ飛んでいる弾・止まって回収待ちの弾）があるか
	/// </summary>
	[[nodiscard]] bool HasOutgoingBullets() const;

	/// <summary>
	/// 止まって、回収待ちの弾があるか（HUD で、呼び戻しを促すため）
	/// </summary>
	[[nodiscard]] bool HasRestingBullets() const;

	/// <summary>
	/// 自機へ戻ってくる途中の弾があるか
	/// </summary>
	[[nodiscard]] bool HasReturningBullets() const;

	/// <summary>
	/// すべての弾を進める。弾は壁で跳ね返り、跳ね返るたびに、強く・大きく・速くなる。
	/// 呼び戻した弾は、recallTarget へ戻り、届いたら受け止めて消える（受け止めた演出を、feedback に入れる）。
	/// 跳ね返った弾（調整値の pierceAfterBounces 回以上）は、敵を貫通し、道のりの上の敵すべてに当たる（同じ敵には、跳ね返るまで1度だけ）。
	/// 跳ね返りを使い切って壁に当たった弾・寿命の尽きた弾は、消えずに、その場で止まって回収待ちになる（敵には当たらない）。
	/// 貫通しない弾が敵に当たったときは、プールへ返却する。
	/// 敵への命中は、そのフレームに飛んだ区間（跳ね返るたびに分かれる）を、前から順に線分で調べるので、
	/// 速い弾が敵をすり抜けず、跳ね返った直後の敵にも当たる（壁の向こうの敵には当たらない）
	/// </summary>
	/// 弾の軌跡・跳ね返り・壁への着弾・敵への命中・撃破を、feedback に入れる
	void Update(float deltaTime, const std::array<Engine::AABB, 4>& walls, EnemyManager& enemies, FeedbackQueue& feedback, const Engine::Vector3& recallTarget);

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

private:
	struct Bullet {
		std::unique_ptr<Engine::Model> model;
		BulletState state;
		float trailTimer = 0.0f;    // 軌跡を出してからの時間
		int shownBounces = -1;      // 見た目（大きさ・色）を合わせた、跳ね返りの回数（-1 は、まだ合わせていない）
		PierceMemory pierced;       // 貫通して、すでに当たった敵（跳ね返ったら・呼び戻したら、忘れる）
		bool returning = false;     // 呼び戻されて、自機へ戻っている途中か
		bool resting = false;       // 速さを失って、その場で回収待ちか（敵には当たらない）
		float restTime = 0.0f;      // 止まってからの時間（見た目の明滅に使う）
	};

	/// <summary>
	/// 弾が進んだ道のりの上の敵に当てる（命中・撃破の演出を、feedback に入れる）。
	/// 貫通する弾は、道のりの上の敵すべてに、手前から順に当たる（すでに当たった敵は、除く）
	/// </summary>
	/// <param name="bounces">この道のりを飛んでいたときの、跳ね返った回数（大きさ・威力の段階）</param>
	/// <returns>貫通しない弾が敵に当たって、消えるなら true</returns>
	static bool HitEnemiesAlong(Bullet& bullet, const Engine::Segment3D& path, int bounces, bool pierces, const Engine::Vector3& direction,
		const RicochetParams& ricochet, EnemyManager& enemies, FeedbackQueue& feedback);

	/// <summary>
	/// 調整値から、跳弾の決まりを作る
	/// </summary>
	[[nodiscard]] RicochetParams GetRicochet() const;

	/// <summary>
	/// モデルの位置と、跳弾の段階に応じた大きさ・色を、弾の状態に合わせる
	/// </summary>
	static void SyncModel(Bullet& bullet, const RicochetParams& ricochet);

	const GameParams* params_ = nullptr;
	std::unique_ptr<Engine::ObjectPool<Bullet>> pool_;
};

} // namespace Shooter
