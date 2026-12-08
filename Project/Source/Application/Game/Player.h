#pragma once
#include <memory>
#include <vector>
#include "CombatMath.h"
#include "GameParams.h"
#include "../../Engine/Collision/Collision3D.h"
#include "../../Engine/Asset/AssetFactory.h"
#include "../../Engine/Math/Matrix4x4.h"
#include "../../Engine/Math/Vector3.h"

namespace Engine { class DebugDraw; }

namespace Shooter {

class Arena;

/// <summary>
/// 自機の武器の光（2本の胴の内側のレールと、エンジンの色）が示す、弾の状態
/// </summary>
enum class WeaponLight {
	kReady,     //!< 撃てる弾がある（水色）
	kEmpty,     //!< 撃てる弾がない（暗い）
	kResting,   //!< 止まって回収待ちの弾がある（橙に点滅。回収を促す）
	kReturning, //!< 弾が戻ってくる途中（白）
};

/// <summary>
/// 自機。移動（加減速つき）、向き、壁との押し戻し、描画を受け持つ。
/// 位置は足元の座標で、当たり判定は、立っているカプセル
/// </summary>
class Player {
public:
	/// <summary>
	/// 見た目のモデルを作る。フォーク型の宇宙船（2本の前へ伸びる胴・中央の胴・翼・風防）が、弾の高さに浮かぶ。
	/// 2本の胴の間には、同時に飛べる弾の数だけ、玉の受け口が並ぶ。どれも光を受けない、ネオンの色
	/// </summary>
	/// <param name="params">調整値（速さ・体力など）。毎フレーム読むので、書き換えると、すぐに効く（体力の最大は、次のプレイから）。
	/// 自機より長く残るもの（GameParamsStore の値）を渡す</param>
	void Initialize(Engine::AssetFactory* assetFactory, const Engine::Vector3& startPosition, const GameParams* params);

	/// <summary>
	/// 1フレーム分、動かす
	/// </summary>
	/// <param name="deltaTime">経過時間（秒）</param>
	/// <param name="moveDirection">移動したい向き（ワールドのXZ平面、長さ0〜1。長さが速さの割合になる）</param>
	/// <param name="arena">壁との押し戻しに使う</param>
	/// <param name="aimDirection">狙っている向き（ワールドのXZ平面、長さ1）。長さが0なら、狙っていないので、進む向きを向く</param>
	void Update(float deltaTime, const Engine::Vector3& moveDirection, const Engine::Vector3& aimDirection, const Arena& arena);

	/// <summary>
	/// ダメージを受ける。無敵中・すでに倒れている場合は、何もしない。受けたら、一定時間の無敵になる
	/// </summary>
	/// <returns>ダメージを受けたら true</returns>
	bool TakeDamage(int amount);

	/// <summary>
	/// 体力が尽きているか（倒れている間は、操作を受け付けない）
	/// </summary>
	[[nodiscard]] bool IsDead() const { return Shooter::IsDead(health_); }

	/// <summary>
	/// 被弾のあとの無敵中か（この間は、ダメージを受けない）
	/// </summary>
	[[nodiscard]] bool IsInvulnerable() const { return health_.invulnerableTime > 0.0f; }

	[[nodiscard]] const Health& GetHealth() const { return health_; }

	/// <summary>
	/// 描画する。無敵の間は、点滅する
	/// </summary>
	void Draw();

	/// <summary>
	/// 当たり判定のカプセル
	/// </summary>
	[[nodiscard]] Engine::Capsule GetCapsule() const;

	/// <summary>
	/// 足元の座標（カメラの追従対象のポインタとしても使えるよう、参照で返す）
	/// </summary>
	[[nodiscard]] const Engine::Vector3& GetPosition() const { return position_; }

	[[nodiscard]] const Engine::Vector3& GetVelocity() const { return velocity_; }

	/// <summary>
	/// 武器の見た目を、弾の状態に合わせる（毎フレーム、描画の前に呼ぶ）
	/// </summary>
	/// <param name="loaded">手元にある（撃てる）弾の数。前の受け口から順に、その数だけ玉が光る</param>
	/// <param name="capacity">同時に飛べる弾の数（受け口の数）</param>
	/// <param name="light">レールとエンジンの光</param>
	void SetWeaponState(int loaded, int capacity, WeaponLight light);

	/// <summary>
	/// 指定の位置へ、すぐに動かす（止まった状態にする。アリーナの広さを変えたときに、内側へ戻すため）
	/// </summary>
	void Teleport(const Engine::Vector3& position);

	/// <summary>
	/// 向きを、すぐに変える（タイトル画面で、自機を回して見せるため）
	/// </summary>
	/// <param name="yaw">向き（ラジアン。0 で +Z を向く）</param>
	void SetYaw(float yaw);

	/// <summary>
	/// 向き（Y軸まわりの角度。+Zが0）
	/// </summary>
	[[nodiscard]] float GetYaw() const { return yaw_; }

	/// <summary>
	/// 当たり判定を、デバッグ表示に追加する
	/// </summary>
	void DrawDebug(Engine::DebugDraw& debugDraw) const;

private:
	/// <summary>
	/// モデルの位置・向きを、現在の状態に合わせる
	/// </summary>
	void SyncModels();

private:
	const GameParams* params_ = nullptr;
	Engine::Vector3 position_ = { 0.0f, 0.0f, 0.0f };
	Engine::Vector3 velocity_ = { 0.0f, 0.0f, 0.0f };
	float yaw_ = 0.0f;

	/// <summary>
	/// 宇宙船の部品1つ。位置・向きは、自機の位置と向きからの、ずれで持つ
	/// </summary>
	struct ShipPart {
		std::unique_ptr<Engine::Object3d> model;
		Engine::Vector3 offset = { 0.0f, 0.0f, 0.0f }; // 自機から見た位置（x: 右、y: 上、z: 前）
		Engine::Vector3 scale = { 1.0f, 1.0f, 1.0f };
		float yaw = 0.0f;                              // 自機の向きに足す、向き（翼の後退角）
	};

	/// <summary>
	/// 部品を、自機の位置・向きに合わせて置く
	/// </summary>
	void PlacePart(ShipPart& part) const;

	std::vector<ShipPart> hull_;   // 色が変わらない部品（胴・翼）
	std::vector<ShipPart> lights_; // 弾の状態で色が変わる部品（レール・エンジン）
	std::vector<ShipPart> slots_;  // 玉の受け口（最大の数だけ作り、同時に飛べる数だけ使う）
	ShipPart canopy_;              // 風防
	ShipPart tray_;                // 受け口の下の受け皿
	std::unique_ptr<Engine::Object3d> ring_; // 足元の光る輪

	// 武器の状態（SetWeaponState で受け取る）
	int loadedShots_ = 0;
	int slotCount_ = 0;
	float slotRadius_ = 0.0f; // 玉の半径（受け口の数で決まる）
	WeaponLight weaponLight_ = WeaponLight::kReady;
	float animTime_ = 0.0f; // 点滅に使う時間

	Health health_;
};

} // namespace Shooter
