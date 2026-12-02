#include "Player.h"
#include "Arena.h"
#include "CombatMath.h"
#include "PlayerMath.h"
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"
#include <cmath>

using namespace Engine;

namespace Shooter {

void Player::Initialize(AssetFactory* assetFactory, const Vector3& startPosition, const GameParams* params) {
	params_ = params;
	position_ = startPosition;
	velocity_ = Vector3{ 0.0f, 0.0f, 0.0f };
	yaw_ = 0.0f;
	health_ = MakeHealth(params_->player.maxHp);

	// 本体: 判定のカプセルと同じ大きさの円柱
	body_ = assetFactory->CreateModelInstance(assetFactory->CreatePrimitiveModelData(PrimitiveType::kCylinder));
	body_->GetScale() = Vector3{ Config::kPlayerRadius * 2.0f, Config::kPlayerHeight, Config::kPlayerRadius * 2.0f };
	body_->SetColor(Vector4{ 0.3f, 0.6f, 1.0f, 1.0f });

	// 鼻: 向いている方向が分かるように、前に突き出す小さな箱
	nose_ = assetFactory->CreateModelInstance(assetFactory->CreatePrimitiveModelData(PrimitiveType::kBox));
	nose_->GetScale() = Vector3{ 0.3f, 0.3f, 0.6f };
	nose_->SetColor(Vector4{ 1.0f, 0.85f, 0.2f, 1.0f });

	SyncModels();
}

void Player::Update(float deltaTime, const Vector3& requestedMove, const Vector3& requestedAim, const Arena& arena) {
	UpdateHealth(health_, deltaTime);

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

void Player::SyncModels() {
	// 倒れたら、灰色にする
	body_->SetColor(IsDead() ? Vector4{ 0.35f, 0.35f, 0.4f, 1.0f } : Vector4{ 0.3f, 0.6f, 1.0f, 1.0f });
	body_->GetTranslate() = Vector3{ position_.x, position_.y + Config::kPlayerHeight * 0.5f, position_.z };

	const Vector3 forward = Vector3{ std::sin(yaw_), 0.0f, std::cos(yaw_) };
	nose_->GetTranslate() = position_ + forward * (Config::kPlayerRadius + 0.15f) + Vector3{ 0.0f, Config::kPlayerHeight * 0.65f, 0.0f };
	nose_->GetRotate() = Vector3{ 0.0f, yaw_, 0.0f };
}

bool Player::TakeDamage(int amount) {
	return Shooter::TakeDamage(health_, amount, params_->player.invulnerableTime);
}

void Player::Teleport(const Vector3& position) {
	position_ = Vector3{ position.x, 0.0f, position.z };
	velocity_ = Vector3{ 0.0f, 0.0f, 0.0f };
	SyncModels();
}

void Player::Draw(const Matrix4x4& viewProjection) {
	// 無敵の間は、点滅して、被弾が分かるようにする
	if (!IsBlinkVisible(health_.invulnerableTime, Config::kBlinkPeriod)) {
		return;
	}
	body_->Draw(viewProjection);
	nose_->Draw(viewProjection);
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
