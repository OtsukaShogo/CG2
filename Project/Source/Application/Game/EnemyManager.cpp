#include "EnemyManager.h"
#include "Arena.h"
#include "EnemyMath.h"
#include "PlayerMath.h"
#include "CombatMath.h"
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"
#include <algorithm>
#include <cmath>

using namespace Engine;

namespace Shooter {

namespace {

// ソーサーの寸法（円柱の基準は、半径0.5・高さ1。箱の基準は、一辺1）
constexpr float kHoverHeight = 0.9f;                         // 円盤が浮かぶ高さ（弾の高さと近く、弾が円盤に当たって見える）
constexpr float kDiscDiameter = Config::kEnemyRadius * 2.0f; // 円盤の直径（当たり判定の太さと同じ）
constexpr float kDiscThickness = 0.14f;
constexpr float kRimDiameter = kDiscDiameter + 0.1f;         // 縁の輪は、円盤から少しはみ出す
constexpr float kRimThickness = 0.05f;
constexpr float kCoreSize = 0.3f;                            // 核（傾けた立方体）の一辺
constexpr float kCoreTilt = 0.6155f;                         // 立方体を、角が上を向くように傾ける角度（atan(1/√2)）
constexpr float kCoreSpin = 2.5f;                            // 核が回る速さ（ラジアン/秒）
constexpr float kBladeRadius = 0.5f;                         // 刃の中心の、円盤の中心からの距離
constexpr float kBladeSpin = 4.0f;                           // 刃が回る速さ（ラジアン/秒。核と逆向き）
constexpr float kTwoPi = 6.2831853f;

// ネオンの色
const Vector4 kBodyColor = { 1.0f, 0.18f, 0.42f, 1.0f };  // 円盤・刃: 赤みの強いマゼンタ
const Vector4 kRimColor = { 1.0f, 0.5f, 0.68f, 1.0f };    // 縁の輪: 明るいピンク
const Vector4 kCoreColor = { 1.0f, 0.62f, 0.8f, 1.0f };   // 核: 白っぽいピンク
const Vector4 kEyeColor = { 1.0f, 0.95f, 0.5f, 1.0f };    // 目: 黄
const Vector4 kGlowColor = { 0.3f, 0.03f, 0.12f, 1.0f };  // 足元: 暗い赤
const Vector4 kFlashColor = { 1.0f, 1.0f, 1.0f, 1.0f };   // 弾を受けた瞬間: 白
const Vector4 kFillColor = { 0.12f, 0.02f, 0.06f, 1.0f };  // 円盤・刃・核の面の内側: 暗い赤（辺と縁の光だけで、形を見せる）
constexpr float kEdgeWidth = 1.6f;                          // 刃と核の、辺の光の太さ（画面のピクセル）
constexpr float kDiscRimStrength = 1.8f;                    // 円盤の側面の光の強さ（円柱は、辺の光でなく、リムライトで縁取る）
constexpr float kDiscRimPower = 2.0f;

// 光を受けない（色のまま明るく見える）モデル
std::unique_ptr<Model> CreateGlowModel(AssetFactory* assetFactory, const std::shared_ptr<ModelData>& data, const Vector4& color) {
	std::unique_ptr<Model> model = assetFactory->CreateModelInstance(data);
	model->SetColor(color);
	model->GetMaterial().SetEnableLighting(false);
	return model;
}

} // namespace

void EnemyManager::Initialize(AssetFactory* assetFactory, size_t capacity, const GameParams* params) {
	params_ = params;
	auto box = assetFactory->CreatePrimitiveModelData(PrimitiveType::kBox);
	auto cylinder = assetFactory->CreatePrimitiveModelData(PrimitiveType::kCylinder);
	pool_ = std::make_unique<ObjectPool<Enemy>>(capacity, [&](size_t) {
		// ネオンの見た目: どれも光を受けず、色のまま明るく見せる
		Enemy enemy;
		enemy.body = CreateGlowModel(assetFactory, cylinder, kBodyColor);
		enemy.rim = CreateGlowModel(assetFactory, cylinder, kRimColor);
		enemy.core = CreateGlowModel(assetFactory, box, kCoreColor);
		for (auto& blade : enemy.blades) {
			blade = CreateGlowModel(assetFactory, box, kBodyColor);
		}
		enemy.eye = CreateGlowModel(assetFactory, box, kEyeColor);
		enemy.glow = CreateGlowModel(assetFactory, cylinder, kGlowColor);
		return enemy;
	});
	scratch_.reserve(capacity);
}

bool EnemyManager::SpawnAt(const Vector3& position, int hp, bool stationary) {
	Enemy* enemy = pool_->Acquire();
	if (!enemy) {
		return false;
	}
	// プールのオブジェクトには、前回の状態が残っているので、すべて設定し直す
	enemy->position = Vector3{ position.x, 0.0f, position.z };
	enemy->velocity = Vector3{ 0.0f, 0.0f, 0.0f };
	enemy->yaw = 0.0f;
	enemy->age = 0.0f;
	enemy->health = MakeHealth((std::max)(hp, 1));
	enemy->hitFlash = 0.0f;
	enemy->stationary = stationary;
	enemy->id = nextId_++;
	if (nextId_ == 0) {
		nextId_ = 1; // 一周しても、0 は使わない
	}
	SyncModels(*enemy);
	return true;
}

void EnemyManager::SyncModels(Enemy& enemy) {
	// 出現演出: 小さい状態から、滑らかに大きくなる（すべての部品を、同じ割合で）
	const float scale = SpawnInScale(enemy.age, Config::kEnemySpawnInTime);
	const Vector3 center = Vector3{ enemy.position.x, kHoverHeight * scale, enemy.position.z };
	// 弾を受けた直後は、目以外が白く光る
	const bool flashing = enemy.hitFlash > 0.0f;

	// 円盤と、縁の光る輪
	enemy.body->GetScale() = Vector3{ kDiscDiameter * scale, kDiscThickness * scale, kDiscDiameter * scale };
	enemy.body->GetTranslate() = center;
	enemy.body->SetColor(flashing ? kFlashColor : kFillColor);
	enemy.body->GetMaterial().SetRim(kBodyColor, flashing ? 0.0f : kDiscRimStrength, kDiscRimPower);
	enemy.rim->GetScale() = Vector3{ kRimDiameter * scale, kRimThickness * scale, kRimDiameter * scale };
	enemy.rim->GetTranslate() = center;
	enemy.rim->SetColor(flashing ? kFlashColor : kRimColor);

	// 核: 立方体を傾けて、角が上下を向くようにし、円盤の上で回す
	const float core = kCoreSize * scale;
	enemy.core->GetScale() = Vector3{ core, core, core };
	enemy.core->GetTranslate() = center + Vector3{ 0.0f, (kDiscThickness * 0.5f + kCoreSize * 0.45f) * scale, 0.0f };
	enemy.core->GetRotate() = Vector3{ kCoreTilt, enemy.age * kCoreSpin, 0.7854f };
	enemy.core->SetColor(flashing ? kFlashColor : kFillColor);
	enemy.core->GetMaterial().SetEdge(kCoreColor, flashing ? 0.0f : kEdgeWidth);

	// 刃: 円盤の周りに等間隔で並べ、核と逆向きに回す。刃の長い辺は、外へ向ける
	for (int i = 0; i < kBladeCount; ++i) {
		const float angle = -enemy.age * kBladeSpin + kTwoPi * static_cast<float>(i) / static_cast<float>(kBladeCount);
		const Vector3 outward = Vector3{ std::sin(angle), 0.0f, std::cos(angle) };
		Model& blade = *enemy.blades[static_cast<size_t>(i)];
		blade.GetScale() = Vector3{ 0.1f * scale, 0.06f * scale, 0.34f * scale };
		blade.GetTranslate() = center + outward * (kBladeRadius * scale);
		blade.GetRotate() = Vector3{ 0.0f, angle, 0.0f };
		blade.SetColor(flashing ? kFlashColor : kFillColor);
		blade.GetMaterial().SetEdge(kBodyColor, flashing ? 0.0f : kEdgeWidth);
	}

	// 足元: 薄い円盤（床の上で、敵の位置と、浮いている高さが分かりやすいように）
	enemy.glow->GetScale() = Vector3{ Config::kEnemyRadius * 2.6f * scale, 0.02f, Config::kEnemyRadius * 2.6f * scale };
	enemy.glow->GetTranslate() = Vector3{ enemy.position.x, 0.012f, enemy.position.z };

	// 目: 円盤の前の縁（自機の方を向く）に付ける
	const Vector3 forward = Vector3{ std::sin(enemy.yaw), 0.0f, std::cos(enemy.yaw) };
	enemy.eye->GetScale() = Vector3{ 0.22f * scale, 0.08f * scale, 0.1f * scale };
	enemy.eye->GetTranslate() = center + forward * (kRimDiameter * 0.5f * scale) + Vector3{ 0.0f, 0.03f * scale, 0.0f };
	enemy.eye->GetRotate() = Vector3{ 0.0f, enemy.yaw, 0.0f };
}

void EnemyManager::Update(float deltaTime, const Vector3& playerPosition, float playerRadius, const Arena& arena, const PhaseParams& phase, bool spawnAllowed) {
	const Vector2 halfExtent = arena.GetHalfExtent();
	const EnemyParams& tuning = params_->enemy;

	// 1) 出現: アリーナの外周の、自機から離れた位置に。間隔・上限・体力は、フェーズで決まる
	if (spawningEnabled_ && spawnAllowed) {
		const int spawns = ConsumeSpawns(spawnTimer_, deltaTime, phase.spawnInterval,
			static_cast<int>(pool_->GetActiveCount()), phase.maxAlive);
		for (int i = 0; i < spawns; ++i) {
			SpawnAt(ChooseSpawnPoint(random_, halfExtent.x, halfExtent.y, Config::kEnemySpawnMargin, playerPosition, tuning.spawnMinDistance),
				tuning.hp + phase.hpBonus);
		}
	} else {
		spawnTimer_ = 0.0f; // 出現を再開したとき、すぐに1体目が出る（間隔の途中から始めない）
	}
	const float speed = tuning.speed * phase.speedScale;

	// 2) 追跡: 自機へ向かって、加速しながら進む（出現演出の間は、動かない）
	scratch_.clear();
	for (Enemy& enemy : *pool_) {
		enemy.age += deltaTime;
		enemy.hitFlash = (std::max)(0.0f, enemy.hitFlash - deltaTime);
		if (enemy.age < Config::kEnemySpawnInTime) {
			continue;
		}
		const Vector3 toPlayer = DirectionToTarget(enemy.position, playerPosition);
		if (enemy.stationary) {
			// その場にとどまり、自機の方を向くだけ（押されて動いても、追いかけない）
			enemy.velocity = Vector3{ 0.0f, 0.0f, 0.0f };
			enemy.yaw = RotateTowardsAngle(enemy.yaw, YawFromDirection(toPlayer, enemy.yaw), tuning.turnSpeed * deltaTime);
			scratch_.push_back(&enemy);
			continue;
		}
		enemy.velocity = ApproachVelocity(enemy.velocity, toPlayer * speed, tuning.acceleration * deltaTime);
		enemy.position += enemy.velocity * deltaTime;

		if (Length(enemy.velocity) > 0.3f) {
			enemy.yaw = RotateTowardsAngle(enemy.yaw, YawFromDirection(enemy.velocity, enemy.yaw), tuning.turnSpeed * deltaTime);
		}
		scratch_.push_back(&enemy);
	}

	// 3) 押し合い: 敵どうしは、お互いに半分ずつ。自機とは、敵だけが押し戻される。群がったときも重なりが残らないよう、4回繰り返す
	const float pairDistance = Config::kEnemyRadius * 2.0f;
	for (int iteration = 0; iteration < 4; ++iteration) {
		for (size_t i = 0; i < scratch_.size(); ++i) {
			for (size_t j = i + 1; j < scratch_.size(); ++j) {
				const Vector3 push = SeparationPush(scratch_[i]->position, scratch_[j]->position, pairDistance);
				if (push.x != 0.0f || push.z != 0.0f) {
					scratch_[i]->position += push * 0.5f;
					scratch_[j]->position -= push * 0.5f;
				}
			}
			scratch_[i]->position += SeparationPush(scratch_[i]->position, playerPosition, Config::kEnemyRadius + playerRadius);
		}
	}

	// 4) 壁との押し戻し（押し合いで、壁にめり込んでいないように、最後に行う）
	for (Enemy* enemy : scratch_) {
		Capsule capsule = MakeUprightCapsule(enemy->position, Config::kEnemyHeight, Config::kEnemyRadius);
		enemy->position += arena.ResolveCapsule(capsule);
		enemy->position.y = 0.0f;
	}

	for (Enemy& enemy : *pool_) {
		SyncModels(enemy);
	}
}

void EnemyManager::Draw(const Matrix4x4& viewProjection) {
	for (Enemy& enemy : *pool_) {
		enemy.glow->Draw(viewProjection);
		enemy.rim->Draw(viewProjection);
		enemy.body->Draw(viewProjection);
		enemy.core->Draw(viewProjection);
		for (auto& blade : enemy.blades) {
			blade->Draw(viewProjection);
		}
		enemy.eye->Draw(viewProjection);
	}
}

void EnemyManager::DrawDebug(DebugDraw& debugDraw) const {
	for (const Enemy& enemy : *pool_) {
		// 出現演出の間は、判定がないので、薄い色で示す
		const bool spawning = enemy.age < Config::kEnemySpawnInTime;
		debugDraw.Draw(MakeUprightCapsule(enemy.position, Config::kEnemyHeight, Config::kEnemyRadius),
			spawning ? DebugColor::kGray : DebugColor::kRed, 12);
	}
}

bool EnemyManager::TryHitByBullet(const Segment3D& path, float bulletRadius, int damage, const PierceMemory* ignore, BulletHit* outHit) {
	// 弾の道のりに、最も手前で当たる敵を探す（出現演出の間は、判定がないので、当たらない。すでに貫通した敵も、除く）
	Enemy* nearest = nullptr;
	float nearestT = 2.0f;
	for (Enemy& enemy : *pool_) {
		if (enemy.age < Config::kEnemySpawnInTime || (ignore && ignore->Contains(enemy.id))) {
			continue;
		}
		float t = 0.0f;
		if (BulletHitsCapsule(path, bulletRadius, MakeUprightCapsule(enemy.position, Config::kEnemyHeight, Config::kEnemyRadius), &t) && t < nearestT) {
			nearestT = t;
			nearest = &enemy;
		}
	}
	if (!nearest) {
		return false;
	}

	BulletHit hit;
	hit.hitPoint = path.start + (path.end - path.start) * nearestT;
	hit.enemyPosition = nearest->position;
	hit.enemyId = nearest->id;
	TakeDamage(nearest->health, damage);
	nearest->hitFlash = Config::kEnemyHitFlashTime;

	const bool killed = IsDead(nearest->health);
	if (killed) {
		pool_->Release(nearest); // 走査中ではないので、安全に返却できる
		++killCount_;
	}
	hit.killed = killed;
	if (outHit) {
		*outHit = hit;
	}
	return true;
}

bool EnemyManager::IsTouchingPlayer(const Vector3& playerPosition, float playerRadius) const {
	for (const Enemy& enemy : *pool_) {
		if (enemy.age >= Config::kEnemySpawnInTime &&
			IsInContact(enemy.position, playerPosition, Config::kEnemyRadius + playerRadius, Config::kContactMargin)) {
			return true;
		}
	}
	return false;
}

int EnemyManager::DestroyAll(FeedbackQueue& feedback) {
	int count = 0;
	for (Enemy& enemy : *pool_) {
		feedback.Push(FeedbackType::kEnemyKilled, enemy.position + Vector3{ 0.0f, Config::kEnemyHeight * 0.5f, 0.0f });
		++count;
	}
	pool_->ReleaseAll(); // 撃破数は、そのまま
	return count;
}

void EnemyManager::Clear() {
	killCount_ = 0;
	if (pool_) {
		pool_->ReleaseAll();
	}
	spawnTimer_ = 0.0f;
}

} // namespace Shooter
