#include "Player.h"
#include "Arena.h"
#include "CombatMath.h"
#include "PlayerMath.h"
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"
#include <algorithm>
#include <cmath>
#include "../../Engine/Asset/ModelManager.h"

using namespace Engine;

namespace Shooter {

namespace {

// フォーク型の宇宙船の寸法（自機の中心から。x: 右、y: 上、z: 前。単位はワールドの長さ）
constexpr float kBoomX = 0.32f;        // 2本の胴の、中心からの横の距離
constexpr float kBoomFront = 0.78f;    // 2本の胴の、前の端
constexpr float kBoomBack = -0.46f;    // 2本の胴の、後ろの端
constexpr float kHullFront = 0.04f;    // 中央の胴の、前の端（受け口は、これより前に並べる）
constexpr float kHullBack = -0.52f;    // 中央の胴の、後ろの端
constexpr float kSlotFront = 0.64f;    // 最も前の受け口
constexpr float kSlotBack = 0.2f;      // 最も後ろの受け口（中央の胴に隠れないよう、胴の前の端より前）
constexpr float kSlotLift = 0.05f;     // 受け口を、胴の中心より少し上げる（斜め上のカメラから、胴に隠れないように）
constexpr float kSlotRadiusMax = 0.085f; // 玉の半径（受け口が多いときは、重ならないよう小さくする）
constexpr int kMaxSlots = 6;           // 受け口の最大の数（同時に飛べる数がこれより多ければ、ここまで並べる）

// ネオンの色
const Vector4 kHullColor = { 0.85f, 0.97f, 1.0f, 1.0f };     // 胴の辺の光: 白に近い水色
const Vector4 kWingColor = { 0.4f, 0.82f, 1.0f, 1.0f };      // 翼の辺の光: 水色（胴と見分けやすく）
const Vector4 kHullFillColor = { 0.03f, 0.08f, 0.13f, 1.0f };// 胴・翼の面の内側: 暗い紺（辺の光だけで、形を見せる）
const Vector4 kCanopyColor = { 0.05f, 0.12f, 0.22f, 1.0f };  // 風防: 暗い紺
const Vector4 kCanopyRimColor = { 0.4f, 0.85f, 1.0f, 1.0f }; // 風防の縁の光: 水色
const Vector4 kDeadColor = { 0.25f, 0.27f, 0.32f, 1.0f };    // 倒れたとき: 光を失った灰色
constexpr float kEdgeWidth = 1.6f;                            // 辺の光の太さ（画面のピクセル）
const Vector4 kReadyColor = { 0.25f, 0.9f, 1.0f, 1.0f };     // 撃てる: 水色
const Vector4 kEmptyColor = { 0.08f, 0.25f, 0.32f, 1.0f };   // 撃てない: 暗い水色
const Vector4 kRestingColor = { 1.0f, 0.55f, 0.15f, 1.0f };  // 回収待ち: 橙
const Vector4 kReturningColor = { 1.0f, 1.0f, 1.0f, 1.0f };  // 戻り中: 白
const Vector4 kSlotLoadedColor = { 0.35f, 0.55f, 1.0f, 1.0f }; // 撃てる玉: 青（跳ね返る前の弾の色。暗い受け皿の上で見えるよう、少し明るく）
const Vector4 kSlotEmptyColor = { 0.02f, 0.05f, 0.1f, 1.0f };// 空の受け口: 受け皿より暗い穴
const Vector4 kTrayColor = { 0.13f, 0.22f, 0.34f, 1.0f };    // 受け皿: 暗い青（玉と、空の穴の、背景になる）

// 光を受けない（色のまま明るく見える）モデル
std::unique_ptr<Object3d> CreateGlowModel(AssetFactory* assetFactory, const std::shared_ptr<Model>& data, const Vector4& color) {
	std::unique_ptr<Object3d> model = assetFactory->CreateObject3d(data);
	model->SetColor(color);
	model->GetMaterial().SetEnableLighting(false);
	return model;
}

} // namespace

void Player::Initialize(AssetFactory* assetFactory, const Vector3& startPosition, const GameParams* params) {
	params_ = params;
	position_ = startPosition;
	velocity_ = Vector3{ 0.0f, 0.0f, 0.0f };
	yaw_ = 0.0f;
	health_ = MakeHealth(params_->player.maxHp);

	// フォーク型の宇宙船: 箱と球を組み合わせ、弾の高さに浮かべる（弾は、2本の胴の間から撃ち出す）
	auto box = ModelManager::GetInstance()->GetPrimitive(PrimitiveType::kBox);
	auto sphere = ModelManager::GetInstance()->GetPrimitive(PrimitiveType::kSphere);
	auto cylinder = ModelManager::GetInstance()->GetPrimitive(PrimitiveType::kCylinder);
	const float y = Config::kBulletHeight;
	const float boomLength = kBoomFront - kBoomBack;
	const float boomCenter = (kBoomFront + kBoomBack) * 0.5f;
	auto addPart = [&](std::vector<ShipPart>& list, const std::shared_ptr<Model>& data, const Vector4& color, const Vector3& offset, const Vector3& scale, float yaw) {
		ShipPart part;
		part.model = CreateGlowModel(assetFactory, data, color);
		part.offset = offset;
		part.scale = scale;
		part.yaw = yaw;
		list.push_back(std::move(part));
	};

	// 胴: 前へ伸びる2本と、その後ろ寄りの中央の胴
	addPart(hull_, box, kHullColor, Vector3{ -kBoomX, y, boomCenter }, Vector3{ 0.16f, 0.2f, boomLength }, 0.0f);
	addPart(hull_, box, kHullColor, Vector3{ kBoomX, y, boomCenter }, Vector3{ 0.16f, 0.2f, boomLength }, 0.0f);
	addPart(hull_, box, kHullColor, Vector3{ 0.0f, y, (kHullFront + kHullBack) * 0.5f }, Vector3{ 0.36f, 0.22f, kHullFront - kHullBack }, 0.0f);
	// 翼: 2本の胴の外側に、後ろへ流れる薄い板
	addPart(hull_, box, kWingColor, Vector3{ -0.6f, y - 0.02f, -0.22f }, Vector3{ 0.5f, 0.05f, 0.3f }, -0.45f);
	addPart(hull_, box, kWingColor, Vector3{ 0.6f, y - 0.02f, -0.22f }, Vector3{ 0.5f, 0.05f, 0.3f }, 0.45f);

	// 光る部品: 2本の胴の内側のレールと、胴の後ろのエンジン（弾の状態で色が変わる）
	addPart(lights_, box, kReadyColor, Vector3{ -kBoomX + 0.09f, y + 0.02f, boomCenter + 0.05f }, Vector3{ 0.04f, 0.07f, boomLength - 0.1f }, 0.0f);
	addPart(lights_, box, kReadyColor, Vector3{ kBoomX - 0.09f, y + 0.02f, boomCenter + 0.05f }, Vector3{ 0.04f, 0.07f, boomLength - 0.1f }, 0.0f);
	addPart(lights_, box, kReadyColor, Vector3{ -kBoomX, y, kBoomBack - 0.04f }, Vector3{ 0.13f, 0.12f, 0.08f }, 0.0f);
	addPart(lights_, box, kReadyColor, Vector3{ kBoomX, y, kBoomBack - 0.04f }, Vector3{ 0.13f, 0.12f, 0.08f }, 0.0f);

	// 玉の受け口: 2本の胴の間に、前から並べる（位置と大きさは、受け口の数で SetWeaponState が決める）
	for (int i = 0; i < kMaxSlots; ++i) {
		addPart(slots_, sphere, kSlotLoadedColor, Vector3{ 0.0f, y + kSlotLift, kSlotFront }, Vector3{ kSlotRadiusMax, kSlotRadiusMax, kSlotRadiusMax }, 0.0f);
	}
	// 受け皿: 受け口の下の、薄い板（床が透けて見えないよう、玉と空の穴の背景にする）
	tray_.model = CreateGlowModel(assetFactory, box, kTrayColor);
	tray_.offset = Vector3{ 0.0f, y - 0.06f, (kSlotFront + kHullFront) * 0.5f + 0.04f };
	tray_.scale = Vector3{ 0.44f, 0.03f, kSlotFront - kHullFront + 0.16f };

	// 風防: 中央の胴の上の、暗い膨らみ（球の基準は半径1）
	canopy_.model = CreateGlowModel(assetFactory, sphere, kCanopyColor);
	canopy_.offset = Vector3{ 0.0f, y + 0.12f, -0.2f };
	canopy_.scale = Vector3{ 0.11f, 0.07f, 0.2f };

	// 足元の輪: 床に置く、薄く広い円盤（暗い水色。床の上で、自機の位置が分かりやすいように）
	ring_ = assetFactory->CreateObject3d(cylinder); // 床に落ちる影の代わり（浮いている高さが分かる）
	ring_->GetScale() = Vector3{ Config::kPlayerRadius * 3.2f, 0.02f, Config::kPlayerRadius * 3.2f };
	ring_->SetColor(Vector4{ 0.08f, 0.4f, 0.55f, 1.0f });
	ring_->GetMaterial().SetEnableLighting(false);

	SetWeaponState(params_->shot.maxBullets, params_->shot.maxBullets, WeaponLight::kReady);
}

void Player::Update(float deltaTime, const Vector3& requestedMove, const Vector3& requestedAim, const Arena& arena) {
	UpdateHealth(health_, deltaTime);
	animTime_ += deltaTime;

	// 倒れている間は、操作を受け付けない（その場で、減速して止まる）
	const Vector3 zero = { 0.0f, 0.0f, 0.0f };
	const bool dead = IsDead();
	const Vector3& moveDirection = dead ? zero : requestedMove;
	const Vector3& aimDirection = dead ? zero : requestedAim;

	// 目標の速度へ、加速（入力をやめたときは、強めに減速）して近づく
	const PlayerParams& tuning = params_->player;
	const Vector3 targetVelocity = moveDirection * tuning.speed;
	const bool hasInput = Length(moveDirection) > 1e-4f;
	const float rate = hasInput ? tuning.acceleration : tuning.deceleration;
	velocity_ = ApproachVelocity(velocity_, targetVelocity, rate * deltaTime);

	position_ += velocity_ * deltaTime;

	// 壁にめり込んだら、押し戻す。壁に向かう速度の成分は、打ち消す（壁に張り付いて、滑るように動く）
	Capsule capsule = GetCapsule();
	const Vector3 correction = arena.ResolveCapsule(capsule);
	if (Dot(correction, correction) > 0.0f) {
		position_ += correction;
		const Vector3 pushDirection = Normalize(correction);
		const float intoWall = Dot(velocity_, pushDirection);
		if (intoWall < 0.0f) {
			velocity_ -= pushDirection * intoWall;
		}
	}
	position_.y = 0.0f;

	// 向き: 狙っている間は、狙う向きへ（移動の向きとは独立）。狙っていなければ、動いている間だけ、進む向きへ。どちらも滑らかに回る
	if (Length(aimDirection) > 1e-4f) {
		yaw_ = RotateTowardsAngle(yaw_, YawFromDirection(aimDirection, yaw_), tuning.turnSpeed * deltaTime);
	} else if (hasInput && Length(velocity_) > 0.5f) {
		const float targetYaw = YawFromDirection(velocity_, yaw_);
		yaw_ = RotateTowardsAngle(yaw_, targetYaw, tuning.turnSpeed * deltaTime);
	}

	SyncModels();
}

void Player::SetWeaponState(int loaded, int capacity, WeaponLight light) {
	slotCount_ = (std::min)((std::max)(capacity, 0), kMaxSlots);
	loadedShots_ = (std::max)(loaded, 0);
	weaponLight_ = light;
	// 受け口を、最も前から最も後ろまで、等間隔に並べる（多いほど、間隔を詰め、玉を小さくして、重ならないようにする）
	const float spacing = slotCount_ > 1 ? (kSlotFront - kSlotBack) / static_cast<float>(slotCount_ - 1) : 0.0f;
	slotRadius_ = slotCount_ > 1 ? (std::min)(kSlotRadiusMax, spacing * 0.42f) : kSlotRadiusMax;
	for (int i = 0; i < kMaxSlots; ++i) {
		slots_[static_cast<size_t>(i)].offset.z = kSlotFront - spacing * static_cast<float>(i);
	}
	SyncModels();
}

void Player::PlacePart(ShipPart& part) const {
	// 自機の向きで回して、自機の位置に足す（right = 右、forward = 前）
	const Vector3 forward = Vector3{ std::sin(yaw_), 0.0f, std::cos(yaw_) };
	const Vector3 right = Vector3{ std::cos(yaw_), 0.0f, -std::sin(yaw_) };
	part.model->GetTranslate() = position_ + right * part.offset.x + forward * part.offset.z + Vector3{ 0.0f, part.offset.y, 0.0f };
	part.model->GetRotate() = Vector3{ 0.0f, yaw_ + part.yaw, 0.0f };
	part.model->GetScale() = part.scale;
}

void Player::SyncModels() {
	const bool dead = IsDead();
	for (ShipPart& part : hull_) {
		PlacePart(part);
	}
	// 胴と翼: 面の内側は暗く、辺だけが光る（ワイヤーフレームのように）。倒れたら、辺の光を失って、暗い灰色にする
	for (size_t i = 0; i < hull_.size(); ++i) {
		const bool wing = i >= 3; // 0〜2: 胴、3〜4: 翼
		Material& material = hull_[i].model->GetMaterial();
		hull_[i].model->SetColor(dead ? kDeadColor : kHullFillColor);
		material.SetEdge(wing ? kWingColor : kHullColor, dead ? 0.0f : kEdgeWidth);
	}
	PlacePart(canopy_);
	canopy_.model->GetMaterial().SetRim(dead ? kDeadColor : kCanopyRimColor, dead ? 0.0f : 1.4f, 2.5f);
	PlacePart(tray_);
	tray_.model->SetColor(dead ? kDeadColor : kTrayColor);

	// レールとエンジン: 弾の状態の色（回収待ちは、橙に点滅して、回収を促す）
	Vector4 lightColor = kReadyColor;
	switch (weaponLight_) {
	case WeaponLight::kReady: lightColor = kReadyColor; break;
	case WeaponLight::kEmpty: lightColor = kEmptyColor; break;
	case WeaponLight::kReturning: lightColor = kReturningColor; break;
	case WeaponLight::kResting: {
		const float blink = 0.5f + 0.5f * std::sin(animTime_ * 8.0f);
		lightColor = Vector4{ kEmptyColor.x + (kRestingColor.x - kEmptyColor.x) * blink, kEmptyColor.y + (kRestingColor.y - kEmptyColor.y) * blink,
			kEmptyColor.z + (kRestingColor.z - kEmptyColor.z) * blink, 1.0f };
		break;
	}
	}
	for (ShipPart& part : lights_) {
		PlacePart(part);
		part.model->SetColor(dead ? kDeadColor : lightColor);
	}

	// 受け口: 前から、撃てる数だけ、黄色い玉が光る。空の受け口は、小さく暗い
	for (int i = 0; i < slotCount_; ++i) {
		ShipPart& slot = slots_[static_cast<size_t>(i)];
		const bool loaded = !dead && i < loadedShots_;
		slot.scale = loaded ? Vector3{ slotRadius_, slotRadius_, slotRadius_ } : Vector3{ slotRadius_ * 0.75f, slotRadius_ * 0.3f, slotRadius_ * 0.75f };
		PlacePart(slot);
		slot.model->SetColor(loaded ? kSlotLoadedColor : kSlotEmptyColor);
	}

	ring_->GetTranslate() = Vector3{ position_.x, 0.01f, position_.z };
	ring_->SetColor(IsDead() ? Vector4{ 0.1f, 0.1f, 0.12f, 1.0f } : Vector4{ 0.08f, 0.4f, 0.55f, 1.0f });
}

bool Player::TakeDamage(int amount) {
	return Shooter::TakeDamage(health_, amount, params_->player.invulnerableTime);
}

void Player::SetYaw(float yaw) {
	yaw_ = yaw;
	SyncModels();
}

void Player::Teleport(const Vector3& position) {
	position_ = Vector3{ position.x, 0.0f, position.z };
	velocity_ = Vector3{ 0.0f, 0.0f, 0.0f };
	SyncModels();
}

void Player::Draw() {
	// 無敵の間は、点滅して、被弾が分かるようにする
	ring_->Draw(); // 足元の輪は、点滅させない（位置を見失わないように）
	if (!IsBlinkVisible(health_.invulnerableTime, Config::kBlinkPeriod)) {
		return;
	}
	for (ShipPart& part : hull_) {
		part.model->Draw();
	}
	for (ShipPart& part : lights_) {
		part.model->Draw();
	}
	tray_.model->Draw();
	for (int i = 0; i < slotCount_; ++i) {
		slots_[static_cast<size_t>(i)].model->Draw();
	}
	canopy_.model->Draw();
}

Capsule Player::GetCapsule() const {
	return MakeUprightCapsule(position_, Config::kPlayerHeight, Config::kPlayerRadius);
}

void Player::DrawDebug(DebugDraw& debugDraw) const {
	debugDraw.Draw(GetCapsule(), DebugColor::kGreen);
	// 速度の向き
	if (Length(velocity_) > 0.1f) {
		debugDraw.Arrow(position_ + Vector3{ 0.0f, 0.1f, 0.0f }, position_ + Vector3{ 0.0f, 0.1f, 0.0f } + velocity_ * 0.3f, DebugColor::kCyan, 0.2f);
	}
}

} // namespace Shooter
