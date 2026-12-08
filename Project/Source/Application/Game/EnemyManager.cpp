#include "EnemyManager.h"
#include "Arena.h"
#include "EnemyMath.h"
#include "PlayerMath.h"
#include "CombatMath.h"
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"
#include <algorithm>
#include <cmath>
#include "../../Engine/Asset/ModelManager.h"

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

// ネオンの色（種類ごと）。面の内側は暗くし、辺と縁の光だけで、形を見せる
struct EnemyLook {
	Vector4 body; // 円盤の縁の光・刃の辺
	Vector4 rim;  // 縁の輪
	Vector4 core; // 核の辺
	Vector4 glow; // 足元
	Vector4 fill; // 面の内側
};
// 通常: 赤みの強いマゼンタ
const EnemyLook kChaserLook = {
	{ 1.0f, 0.18f, 0.42f, 1.0f }, { 1.0f, 0.5f, 0.68f, 1.0f }, { 1.0f, 0.62f, 0.8f, 1.0f },
	{ 0.3f, 0.03f, 0.12f, 1.0f }, { 0.12f, 0.02f, 0.06f, 1.0f } };
// 砲台: 橙（撃ってくる敵だと、色で分かるように）
const EnemyLook kTurretLook = {
	{ 1.0f, 0.5f, 0.08f, 1.0f }, { 1.0f, 0.75f, 0.35f, 1.0f }, { 1.0f, 0.85f, 0.5f, 1.0f },
	{ 0.3f, 0.12f, 0.02f, 1.0f }, { 0.12f, 0.05f, 0.01f, 1.0f } };
// 大型: 紫
const EnemyLook kBruteLook = {
	{ 0.62f, 0.28f, 1.0f, 1.0f }, { 0.8f, 0.6f, 1.0f, 1.0f }, { 0.88f, 0.78f, 1.0f, 1.0f },
	{ 0.14f, 0.05f, 0.3f, 1.0f }, { 0.05f, 0.02f, 0.12f, 1.0f } };

const EnemyLook& LookOf(EnemyKind kind) {
	switch (kind) {
	case EnemyKind::kTurret: return kTurretLook;
	case EnemyKind::kBrute:  return kBruteLook;
	default:                 return kChaserLook;
	}
}

const Vector4 kEyeColor = { 1.0f, 0.95f, 0.5f, 1.0f };    // 目: 黄
const Vector4 kFlashColor = { 1.0f, 1.0f, 1.0f, 1.0f };   // 弾を受けた瞬間: 白
constexpr float kEdgeWidth = 1.6f;                          // 刃と核の、辺の光の太さ（画面のピクセル）
constexpr float kDiscRimStrength = 1.8f;                    // 円盤の側面の光の強さ（円柱は、辺の光でなく、リムライトで縁取る）
constexpr float kDiscRimPower = 2.0f;

// 砲台
constexpr float kBarrelLength = 0.55f;   // 砲身の長さ（大きさの倍率1のとき）
constexpr float kBarrelThickness = 0.14f;
constexpr float kMuzzleDistance = 0.75f; // 砲台の中心から、弾が出る位置までの距離
constexpr float kLegTilt = 0.5f;         // 砲台の脚（刃）の、下向きの傾き（ラジアン）

Vector4 MixColor(const Vector4& a, const Vector4& b, float t) {
	return Vector4{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t };
}

// 光を受けない（色のまま明るく見える）モデル
std::unique_ptr<Object3d> CreateGlowModel(AssetFactory* assetFactory, const std::shared_ptr<Model>& data, const Vector4& color) {
	std::unique_ptr<Object3d> model = assetFactory->CreateObject3d(data);
	model->SetColor(color);
	model->GetMaterial().SetEnableLighting(false);
	return model;
}

} // namespace

void EnemyManager::Initialize(AssetFactory* assetFactory, size_t capacity, const GameParams* params) {
	params_ = params;
	auto box = ModelManager::GetInstance()->GetPrimitive(PrimitiveType::kBox);
	auto cylinder = ModelManager::GetInstance()->GetPrimitive(PrimitiveType::kCylinder);
	pool_ = std::make_unique<ObjectPool<Enemy>>(capacity, [&](size_t) {
		// ネオンの見た目: どれも光を受けず、色のまま明るく見せる
		Enemy enemy;
		enemy.body = CreateGlowModel(assetFactory, cylinder, kChaserLook.fill);
		enemy.rim = CreateGlowModel(assetFactory, cylinder, kChaserLook.rim);
		enemy.core = CreateGlowModel(assetFactory, box, kChaserLook.fill);
		for (auto& blade : enemy.blades) {
			blade = CreateGlowModel(assetFactory, box, kChaserLook.fill);
		}
		enemy.eye = CreateGlowModel(assetFactory, box, kEyeColor);
		enemy.glow = CreateGlowModel(assetFactory, cylinder, kChaserLook.glow);
		enemy.barrel = CreateGlowModel(assetFactory, box, kTurretLook.fill);
		return enemy;
	});
	scratch_.reserve(capacity);
}

float EnemyManager::RadiusOf(const Enemy& enemy) {
	return Config::kEnemyRadius * enemy.size;
}

Capsule EnemyManager::CapsuleOf(const Enemy& enemy) {
	return MakeUprightCapsule(enemy.position, Config::kEnemyHeight * enemy.size, RadiusOf(enemy));
}

bool EnemyManager::SpawnAt(EnemyKind kind, const Vector3& position, int hp, bool stationary) {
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
	enemy->kind = kind;
	enemy->stationary = stationary || kind == EnemyKind::kTurret; // 砲台は、常にその場にとどまる
	enemy->size = kind == EnemyKind::kBrute ? params_->enemy.bruteSize : 1.0f;
	enemy->fireTimer = 0.0f;
	enemy->charge = 0.0f;
	enemy->id = nextId_++;
	if (nextId_ == 0) {
		nextId_ = 1; // 一周しても、0 は使わない
	}
	SyncModels(*enemy);
	return true;
}

void EnemyManager::SyncModels(Enemy& enemy) {
	// 出現演出: 小さい状態から、滑らかに大きくなる（すべての部品を、同じ割合で）。大型は、すべての部品を大きくする
	const float spawnScale = SpawnInScale(enemy.age, Config::kEnemySpawnInTime);
	const float scale = spawnScale * enemy.size;
	const Vector3 center = Vector3{ enemy.position.x, kHoverHeight * spawnScale, enemy.position.z };
	const EnemyLook& look = LookOf(enemy.kind);
	const bool turret = enemy.kind == EnemyKind::kTurret;
	// 弾を受けた直後は、目以外が白く光る
	const bool flashing = enemy.hitFlash > 0.0f;
	// 砲台が撃つ前: 核と砲身の光が、白くなっていく（撃つ合図）
	const float charge = turret ? enemy.charge : 0.0f;
	const Vector4 coreEdge = MixColor(look.core, kFlashColor, charge);

	// 円盤と、縁の光る輪
	enemy.body->GetScale() = Vector3{ kDiscDiameter * scale, kDiscThickness * scale, kDiscDiameter * scale };
	enemy.body->GetTranslate() = center;
	enemy.body->SetColor(flashing ? kFlashColor : look.fill);
	enemy.body->GetMaterial().SetRim(look.body, flashing ? 0.0f : kDiscRimStrength, kDiscRimPower);
	enemy.rim->GetScale() = Vector3{ kRimDiameter * scale, kRimThickness * scale, kRimDiameter * scale };
	enemy.rim->GetTranslate() = center;
	enemy.rim->SetColor(flashing ? kFlashColor : look.rim);

	// 核: 立方体を傾けて、角が上下を向くようにし、円盤の上で回す（砲台は、撃つ前に、ふくらむ）
	const float core = kCoreSize * scale * (1.0f + 0.3f * charge);
	enemy.core->GetScale() = Vector3{ core, core, core };
	enemy.core->GetTranslate() = center + Vector3{ 0.0f, (kDiscThickness * 0.5f + kCoreSize * 0.45f) * scale, 0.0f };
	enemy.core->GetRotate() = Vector3{ kCoreTilt, enemy.age * kCoreSpin * (1.0f + 3.0f * charge), 0.7854f };
	enemy.core->SetColor(flashing ? kFlashColor : look.fill);
	enemy.core->GetMaterial().SetEdge(coreEdge, flashing ? 0.0f : kEdgeWidth);

	// 刃: 円盤の周りに等間隔で並べ、核と逆向きに回す。刃の長い辺は、外へ向ける。
	// 砲台は、回らずに、下へ傾けて、地面に立つ脚にする
	for (int i = 0; i < kBladeCount; ++i) {
		const float spin = turret ? 0.0f : -enemy.age * kBladeSpin;
		const float angle = spin + kTwoPi * static_cast<float>(i) / static_cast<float>(kBladeCount) + (turret ? kTwoPi / 6.0f : 0.0f);
		const Vector3 outward = Vector3{ std::sin(angle), 0.0f, std::cos(angle) };
		Object3d& blade = *enemy.blades[static_cast<size_t>(i)];
		blade.GetScale() = Vector3{ 0.1f * scale, 0.06f * scale, 0.34f * scale };
		if (turret) {
			blade.GetTranslate() = center + outward * (kBladeRadius * scale) - Vector3{ 0.0f, 0.15f * scale, 0.0f };
			blade.GetRotate() = Vector3{ kLegTilt, angle, 0.0f };
		} else {
			blade.GetTranslate() = center + outward * (kBladeRadius * scale);
			blade.GetRotate() = Vector3{ 0.0f, angle, 0.0f };
		}
		blade.SetColor(flashing ? kFlashColor : look.fill);
		blade.GetMaterial().SetEdge(look.body, flashing ? 0.0f : kEdgeWidth);
	}

	// 足元: 薄い円盤（床の上で、敵の位置と、浮いている高さが分かりやすいように）
	enemy.glow->GetScale() = Vector3{ Config::kEnemyRadius * 2.6f * scale, 0.02f, Config::kEnemyRadius * 2.6f * scale };
	enemy.glow->GetTranslate() = Vector3{ enemy.position.x, 0.012f, enemy.position.z };
	enemy.glow->SetColor(look.glow);

	// 目: 円盤の前の縁（自機の方を向く）に付ける
	const Vector3 forward = Vector3{ std::sin(enemy.yaw), 0.0f, std::cos(enemy.yaw) };
	enemy.eye->GetScale() = Vector3{ 0.22f * scale, 0.08f * scale, 0.1f * scale };
	enemy.eye->GetTranslate() = center + forward * (kRimDiameter * 0.5f * scale) + Vector3{ 0.0f, 0.03f * scale, 0.0f };
	enemy.eye->GetRotate() = Vector3{ 0.0f, enemy.yaw, 0.0f };

	// 砲身（砲台だけ）: 核の高さから、自機の方へ突き出す。撃つ前に、辺が白く光る
	if (turret) {
		enemy.barrel->GetScale() = Vector3{ kBarrelThickness * scale, kBarrelThickness * scale, kBarrelLength * scale };
		enemy.barrel->GetTranslate() = center + forward * (kBarrelLength * 0.5f * scale + 0.15f * scale) + Vector3{ 0.0f, 0.12f * scale, 0.0f };
		enemy.barrel->GetRotate() = Vector3{ 0.0f, enemy.yaw, 0.0f };
		enemy.barrel->SetColor(flashing ? kFlashColor : MixColor(look.fill, look.body, charge));
		enemy.barrel->GetMaterial().SetEdge(coreEdge, flashing ? 0.0f : kEdgeWidth);
	}
}

void EnemyManager::Update(float deltaTime, const Vector3& playerPosition, float playerRadius, const Arena& arena, const PhaseParams& phase, bool spawnAllowed) {
	const Vector2 halfExtent = arena.GetHalfExtent();
	const EnemyParams& tuning = params_->enemy;

	shotRequests_.clear();
	chargeStarts_.clear();

	// 1) 出現: 間隔・上限・種類の割合は、フェーズで決まる。
	// 通常・大型は、アリーナの外周の、自機から離れた位置に。砲台は、アリーナの内側の、自機から離れた位置に
	if (spawningEnabled_ && spawnAllowed) {
		const int spawns = ConsumeSpawns(spawnTimer_, deltaTime, phase.spawnInterval,
			static_cast<int>(pool_->GetActiveCount()), phase.maxAlive);
		int turrets = 0;
		for (const Enemy& enemy : *pool_) {
			turrets += enemy.kind == EnemyKind::kTurret ? 1 : 0;
		}
		std::uniform_real_distribution<float> roll(0.0f, 1.0f);
		for (int i = 0; i < spawns; ++i) {
			const EnemyKind kind = ChooseEnemyKind(roll(random_), phase.turretChance, phase.bruteChance, turrets < tuning.turretMaxAlive);
			switch (kind) {
			case EnemyKind::kTurret:
				if (SpawnAt(kind, ChooseInteriorPoint(random_, halfExtent.x, halfExtent.y, Config::kEnemySpawnMargin + 1.0f, playerPosition, tuning.turretSpawnMinDistance),
					tuning.turretHp)) {
					++turrets;
				}
				break;
			case EnemyKind::kBrute:
				SpawnAt(kind, ChooseSpawnPoint(random_, halfExtent.x, halfExtent.y, Config::kEnemySpawnMargin + Config::kEnemyRadius * (tuning.bruteSize - 1.0f),
					playerPosition, tuning.spawnMinDistance), tuning.bruteHp);
				break;
			default:
				SpawnAt(kind, ChooseSpawnPoint(random_, halfExtent.x, halfExtent.y, Config::kEnemySpawnMargin, playerPosition, tuning.spawnMinDistance),
					tuning.hp + phase.hpBonus);
				break;
			}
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
			// その場にとどまり、自機の方を向くだけ（押されても、動かない）
			enemy.velocity = Vector3{ 0.0f, 0.0f, 0.0f };
			enemy.yaw = RotateTowardsAngle(enemy.yaw, YawFromDirection(toPlayer, enemy.yaw), tuning.turnSpeed * deltaTime);
			if (enemy.kind == EnemyKind::kTurret) {
				// 砲台: 溜めてから、自機の方へ撃つ（撃つ向きは、撃つ瞬間の自機の方。向きの回転が遅れていても、外さない）
				const float previousCharge = enemy.charge;
				const TurretChargeResult fire = AdvanceTurretCharge(enemy.fireTimer, deltaTime, tuning.turretFireInterval, tuning.turretWindup);
				enemy.charge = fire.charge;
				if (previousCharge <= 0.0f && fire.charge > 0.0f && !fire.fire) {
					chargeStarts_.push_back(enemy.position); // 溜めを始めた（撃つ合図の音）
				}
				if (fire.fire && (toPlayer.x != 0.0f || toPlayer.z != 0.0f)) {
					EnemyShotRequest request;
					request.direction = toPlayer;
					request.origin = Vector3{ enemy.position.x, Config::kBulletHeight, enemy.position.z } + toPlayer * (kMuzzleDistance * enemy.size);
					shotRequests_.push_back(request);
				}
			}
			scratch_.push_back(&enemy);
			continue;
		}
		const float kindSpeed = enemy.kind == EnemyKind::kBrute ? speed * tuning.bruteSpeedScale : speed;
		enemy.velocity = ApproachVelocity(enemy.velocity, toPlayer * kindSpeed, tuning.acceleration * deltaTime);
		enemy.position += enemy.velocity * deltaTime;

		if (Length(enemy.velocity) > 0.3f) {
			enemy.yaw = RotateTowardsAngle(enemy.yaw, YawFromDirection(enemy.velocity, enemy.yaw), tuning.turnSpeed * deltaTime);
		}
		scratch_.push_back(&enemy);
	}

	// 3) 押し合い: 敵どうしは、お互いに半分ずつ（その場にとどまる敵は動かず、相手だけが押される）。
	// 自機とは、敵だけが押し戻される（とどまる敵は、押されない）。群がったときも重なりが残らないよう、4回繰り返す
	for (int iteration = 0; iteration < 4; ++iteration) {
		for (size_t i = 0; i < scratch_.size(); ++i) {
			Enemy& a = *scratch_[i];
			for (size_t j = i + 1; j < scratch_.size(); ++j) {
				Enemy& b = *scratch_[j];
				if (a.stationary && b.stationary) {
					continue;
				}
				const Vector3 push = SeparationPush(a.position, b.position, RadiusOf(a) + RadiusOf(b));
				if (push.x != 0.0f || push.z != 0.0f) {
					const float shareA = a.stationary ? 0.0f : (b.stationary ? 1.0f : 0.5f);
					a.position += push * shareA;
					b.position -= push * (1.0f - shareA);
				}
			}
			if (!a.stationary) {
				a.position += SeparationPush(a.position, playerPosition, RadiusOf(a) + playerRadius);
			}
		}
	}

	// 4) 壁との押し戻し（押し合いで、壁にめり込んでいないように、最後に行う）
	for (Enemy* enemy : scratch_) {
		Capsule capsule = CapsuleOf(*enemy);
		enemy->position += arena.ResolveCapsule(capsule);
		enemy->position.y = 0.0f;
	}

	for (Enemy& enemy : *pool_) {
		SyncModels(enemy);
	}
}

void EnemyManager::Draw() {
	for (Enemy& enemy : *pool_) {
		enemy.glow->Draw();
		enemy.rim->Draw();
		enemy.body->Draw();
		enemy.core->Draw();
		for (auto& blade : enemy.blades) {
			blade->Draw();
		}
		enemy.eye->Draw();
		if (enemy.kind == EnemyKind::kTurret) {
			enemy.barrel->Draw();
		}
	}
}

void EnemyManager::DrawDebug(DebugDraw& debugDraw) const {
	for (const Enemy& enemy : *pool_) {
		// 出現演出の間は、判定がないので、薄い色で示す
		const bool spawning = enemy.age < Config::kEnemySpawnInTime;
		debugDraw.Draw(CapsuleOf(enemy), spawning ? DebugColor::kGray : DebugColor::kRed, 12);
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
		if (BulletHitsCapsule(path, bulletRadius, CapsuleOf(enemy), &t) && t < nearestT) {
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
	hit.enemySize = nearest->size;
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
			IsInContact(enemy.position, playerPosition, RadiusOf(enemy) + playerRadius, Config::kContactMargin)) {
			return true;
		}
	}
	return false;
}

int EnemyManager::DestroyAll(FeedbackQueue& feedback) {
	int count = 0;
	for (Enemy& enemy : *pool_) {
		feedback.Push(FeedbackType::kEnemyKilled, enemy.position + Vector3{ 0.0f, Config::kEnemyHeight * 0.5f, 0.0f }, Vector3{ 0.0f, 0.0f, 0.0f }, 0, enemy.size);
		++count;
	}
	pool_->ReleaseAll(); // 撃破数は、そのまま
	shotRequests_.clear();
	return count;
}

void EnemyManager::Clear() {
	killCount_ = 0;
	if (pool_) {
		pool_->ReleaseAll();
	}
	shotRequests_.clear();
	spawnTimer_ = 0.0f;
}

} // namespace Shooter
