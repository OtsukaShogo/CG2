#pragma once
#include <array>
#include <memory>
#include "GameParams.h"
#include "../../Engine/Collision/Collision3D.h"
#include "../../Engine/Graphics/AssetFactory.h"
#include "../../Engine/Graphics/TextureManager.h"
#include "../../Engine/Math/Matrix4x4.h"
#include "../../Engine/Math/Vector2.h"

namespace Engine { class DebugDraw; }

namespace Shooter {

/// <summary>
/// 壁で囲まれた戦場。地面と4枚の壁（見た目と判定）を持つ。広さは、遊びながら変えられる。
/// 見た目はネオン: 暗い床に青い格子、暗い壁の内側の縁に、光る線。弾が当たった壁は、線が白く光る
/// </summary>
class Arena {
public:
	/// <summary>
	/// 地面と壁のモデルを作り、指定の広さに並べる
	/// </summary>
	void Initialize(Engine::AssetFactory* assetFactory, const ArenaParams& size);

	/// <summary>
	/// 広さを変える（壁の判定と、地面・壁の見た目を、並べ直す）
	/// </summary>
	void Resize(const ArenaParams& size);

	/// <summary>
	/// 位置を、アリーナの内側（壁から margin だけ離れた範囲）に収める。高さは変えない
	/// </summary>
	[[nodiscard]] Engine::Vector3 ClampInside(const Engine::Vector3& position, float margin) const;

	/// <summary>
	/// 壁の光を、時間で弱める（毎フレーム呼ぶ）
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// point に最も近い壁の線を、白く光らせる（弾が壁に当たったとき）
	/// </summary>
	void FlashNear(const Engine::Vector3& point);

	/// <summary>
	/// 地面と壁を描画する
	/// </summary>
	void Draw(const Engine::Matrix4x4& viewProjection);

	/// <summary>
	/// カプセルが壁にめり込んでいたら、押し戻す（角でも抜けないよう、数回繰り返す）。
	/// 押し戻した量（水平方向）を返す
	/// </summary>
	Engine::Vector3 ResolveCapsule(Engine::Capsule& capsule) const;

	/// <summary>
	/// 中心から壁の内側までの長さ（X, Z）
	/// </summary>
	[[nodiscard]] Engine::Vector2 GetHalfExtent() const;

	/// <summary>
	/// 壁の判定（AABB）
	/// </summary>
	[[nodiscard]] const std::array<Engine::AABB, 4>& GetWalls() const { return walls_; }

	/// <summary>
	/// 壁の判定を、デバッグ表示に追加する
	/// </summary>
	void DrawDebug(Engine::DebugDraw& debugDraw) const;

private:
	static constexpr int kWallCount = 4;

	/// <summary>
	/// 今の広さで、壁の判定と、地面・壁の見た目を並べる
	/// </summary>
	void Layout();

	/// <summary>
	/// 壁の線の色を、光の強さに合わせる
	/// </summary>
	void SyncRimColors();

	Engine::Vector2 halfExtent_ = { 0.0f, 0.0f };
	std::array<Engine::AABB, 4> walls_ = {};
	std::unique_ptr<Engine::Model> ground_;
	std::array<std::unique_ptr<Engine::Model>, kWallCount> wallModels_;
	std::array<std::unique_ptr<Engine::Model>, kWallCount> topRims_;  // 壁の内側の、上の縁の光る線
	std::array<std::unique_ptr<Engine::Model>, kWallCount> baseRims_; // 壁の内側の、床との境目の光る線
	std::array<float, kWallCount> flash_ = {};                         // 壁ごとの光の強さ（1 で真っ白、時間で 0 へ）
	Engine::TextureHandle groundTexture_; // 地面の模様（Modelはテクスチャを所有しないので、ここで保持する）
};

} // namespace Shooter
