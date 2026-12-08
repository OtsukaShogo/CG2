#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include <random>
#include <vector>
#include "CombatMath.h"
#include "EnemyMath.h"
#include "FeedbackEvent.h"
#include "GameParams.h"
#include "ShootingMath.h"
#include "../../Engine/Containers/ObjectPool.h"
#include "../../Engine/Asset/AssetFactory.h"
#include "../../Engine/Math/Matrix4x4.h"
#include "../../Engine/Math/Vector3.h"

namespace Engine { class DebugDraw; }

namespace Shooter {

class Arena;

/// <summary>
/// 砲台が、このフレームに撃った弾（EnemyShotManager に渡して、飛ばす）
/// </summary>
struct EnemyShotRequest {
	Engine::Vector3 origin = { 0.0f, 0.0f, 0.0f };    //!< 撃つ位置（砲口。弾の高さ）
	Engine::Vector3 direction = { 0.0f, 0.0f, 1.0f }; //!< 撃つ向き（水平、長さ1）
};

/// <summary>
/// 敵をまとめて管理する。敵はプールで使い回すので、出現のたびにモデルを作り直さない。
/// 出現（アリーナの外周から、自機から離れた位置に。砲台は、アリーナの内側に）、自機への追跡、
/// 敵どうし・自機・壁との押し合い、砲台の射撃（撃つ弾は、GetShotRequests で受け取る）を受け持つ。
/// 敵の種類は、通常（追いかける）・砲台（動かずに撃つ）・大型（大きく硬く、遅く追いかける）
/// </summary>
class EnemyManager {
public:
	/// <summary>
	/// 敵のプール（容量ぶんのモデルを、最初に1度だけ作る）を用意する
	/// </summary>
	/// <param name="params">調整値（速さ・体力など）。毎フレーム読むので、書き換えると、すぐに効く。
	/// 敵より長く残るもの（GameParamsStore の値）を渡す</param>
	void Initialize(Engine::AssetFactory* assetFactory, size_t capacity, const GameParams* params);

	/// <summary>
	/// 1フレーム進める（出現 → 追跡 → 押し合い → 壁との押し戻し）
	/// </summary>
	/// <param name="playerPosition">自機の位置（足元）</param>
	/// <param name="playerRadius">自機の半径（敵が自機にめり込まないように）</param>
	/// <param name="phase">今のフェーズ（出現の間隔・上限、速さの倍率、体力の上乗せ）</param>
	/// <param name="spawnAllowed">新しい敵を出してよいか（フェーズの合間・クリアのあとは false）</param>
	void Update(float deltaTime, const Engine::Vector3& playerPosition, float playerRadius, const Arena& arena, const PhaseParams& phase, bool spawnAllowed);

	/// <summary>
	/// 指定の位置に、敵を1体出す（出現演出から始まる）。プールが満杯なら、何もしない
	/// </summary>
	/// <param name="kind">敵の種類（大きさ・速さ・撃つかが決まる）</param>
	/// <param name="hp">体力</param>
	/// <param name="stationary">true なら、自機を追わずに、その場にとどまる（自機の方を向くだけ。チュートリアルの的）。砲台は、常にとどまる</param>
	/// <returns>出せた場合は true</returns>
	bool SpawnAt(EnemyKind kind, const Engine::Vector3& position, int hp, bool stationary = false);

	/// <summary>
	/// このフレームの Update で、砲台が撃った弾（次の Update で、空に戻る）
	/// </summary>
	[[nodiscard]] const std::vector<EnemyShotRequest>& GetShotRequests() const { return shotRequests_; }

	/// <summary>
	/// このフレームの Update で、撃つ前の溜めを始めた砲台の位置（溜めの音を鳴らすため。次の Update で、空に戻る）
	/// </summary>
	[[nodiscard]] const std::vector<Engine::Vector3>& GetChargeStarts() const { return chargeStarts_; }

	/// <summary>
	/// すべての敵を、爆発させて消す（フェーズを生き残ったとき）。撃破数には数えない。
	/// 爆発の演出は、feedback に入れる
	/// </summary>
	/// <returns>消した敵の数</returns>
	int DestroyAll(FeedbackQueue& feedback);

	/// <summary>
	/// 弾が敵に当たった結果
	/// </summary>
	struct BulletHit {
		Engine::Vector3 hitPoint = { 0.0f, 0.0f, 0.0f };      //!< 当たった位置（弾の中心）
		Engine::Vector3 enemyPosition = { 0.0f, 0.0f, 0.0f }; //!< 当たった敵の足元の位置（倒した敵の位置を、演出に使うため）
		uint32_t enemyId = 0;                                 //!< 当たった敵の番号（貫通する弾が、同じ敵に当て続けないように覚える）
		float enemySize = 1.0f;                               //!< 当たった敵の大きさの倍率（倒したときの爆発の大きさに使う）
		bool killed = false;                                  //!< 倒したか
	};

	/// <summary>
	/// 弾が進んだ道のり（線分）に、最も手前で当たる敵にダメージを与える。体力が尽きた敵は、消える。
	/// 出現演出の間の敵と、ignore に覚えてある敵（貫通する弾が、すでに当たった敵）には、当たらない。
	/// 貫通する弾は、当たらなくなるまで繰り返し呼ぶと、道のりの上の敵に、手前から順に当たる
	/// </summary>
	/// <param name="path">弾の前の位置から、今の位置までの線分</param>
	/// <param name="ignore">当てない敵（不要なら nullptr）</param>
	/// <param name="outHit">当たった結果（当たった場合のみ書き込まれる。不要なら nullptr）</param>
	/// <returns>どれかの敵に当たったか</returns>
	bool TryHitByBullet(const Engine::Segment3D& path, float bulletRadius, int damage, const PierceMemory* ignore, BulletHit* outHit);

	/// <summary>
	/// 自機に触れている敵がいるか（出現演出の終わった敵だけが対象）
	/// </summary>
	[[nodiscard]] bool IsTouchingPlayer(const Engine::Vector3& playerPosition, float playerRadius) const;

	/// <summary>
	/// 倒した敵の数（Clear で0に戻る）
	/// </summary>
	[[nodiscard]] int GetKillCount() const { return killCount_; }

	/// <summary>
	/// 敵を描画する
	/// </summary>
	void Draw();

	/// <summary>
	/// 敵の判定（カプセル）を、デバッグ表示に追加する
	/// </summary>
	void DrawDebug(Engine::DebugDraw& debugDraw) const;

	/// <summary>
	/// すべての敵を消す
	/// </summary>
	void Clear();

	/// <summary>
	/// 自動の出現を、オン・オフする（デバッグ用）
	/// </summary>
	void SetSpawningEnabled(bool enabled) { spawningEnabled_ = enabled; }
	[[nodiscard]] bool IsSpawningEnabled() const { return spawningEnabled_; }

	/// <summary>
	/// 生きている敵の数
	/// </summary>
	[[nodiscard]] size_t GetActiveCount() const { return pool_ ? pool_->GetActiveCount() : 0; }

private:
	static constexpr int kBladeCount = 3; // 円盤の周りを回る刃の数

	// 見た目はソーサー（円盤の無人機）: 刃が回る円盤の上に、回る結晶の核を載せ、前に目を付ける
	struct Enemy {
		std::unique_ptr<Engine::Object3d> body; // 円盤（薄い円柱）
		std::unique_ptr<Engine::Object3d> rim;  // 円盤の縁の、光る輪（円盤より少し大きく薄い円柱）
		std::unique_ptr<Engine::Object3d> core; // 円盤の上で回る、結晶の核（傾けた立方体）
		std::array<std::unique_ptr<Engine::Object3d>, kBladeCount> blades; // 円盤の周りを回る刃（触ると危ないことを示す）
		std::unique_ptr<Engine::Object3d> eye;  // 向きが分かるように、前の縁に付ける小さな箱
		std::unique_ptr<Engine::Object3d> glow; // 足元の、暗く光る円盤
		Engine::Vector3 position = { 0.0f, 0.0f, 0.0f };
		Engine::Vector3 velocity = { 0.0f, 0.0f, 0.0f };
		float yaw = 0.0f;
		float age = 0.0f; // 出現してからの時間
		Health health;
		float hitFlash = 0.0f; // 弾を受けて、白く光る残り時間
		uint32_t id = 0;       // 出現するたびに振る番号（プールで使い回しても、別の敵として見分ける）
		bool stationary = false; // 自機を追わずに、その場にとどまる（押されても、動かない）
		EnemyKind kind = EnemyKind::kChaser;
		float size = 1.0f;       // 大きさの倍率（見た目と当たり判定。大型は大きい）
		float fireTimer = 0.0f;  // 砲台: 前に撃ってからの時間
		float charge = 0.0f;     // 砲台: 撃つ前の光り具合（0〜1）
		std::unique_ptr<Engine::Object3d> barrel; // 砲台: 自機の方を向く砲身（砲台だけ描く）
	};

	/// <summary>
	/// 敵の半径（大きさの倍率を掛けたもの）
	/// </summary>
	static float RadiusOf(const Enemy& enemy);

	/// <summary>
	/// 敵の当たり判定のカプセル
	/// </summary>
	static Engine::Capsule CapsuleOf(const Enemy& enemy);

	/// <summary>
	/// モデルの位置・向き・大きさを、現在の状態に合わせる
	/// </summary>
	static void SyncModels(Enemy& enemy);

private:
	const GameParams* params_ = nullptr;
	std::unique_ptr<Engine::ObjectPool<Enemy>> pool_;
	std::vector<Enemy*> scratch_; // 押し合いの計算に使う、出現演出の終わった敵の一覧（毎フレーム使い回す）
	std::vector<EnemyShotRequest> shotRequests_; // このフレームに、砲台が撃った弾
	std::vector<Engine::Vector3> chargeStarts_;  // このフレームに、溜めを始めた砲台の位置
	std::mt19937 random_{ std::random_device{}() };
	float spawnTimer_ = 0.0f;
	uint32_t nextId_ = 1; // 次に出現する敵の番号（0 は使わない）
	int killCount_ = 0;
	bool spawningEnabled_ = true;
};

} // namespace Shooter
