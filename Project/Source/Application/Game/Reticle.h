#pragma once
#include <array>
#include <memory>
#include "../../Engine/Graphics/AssetFactory.h"
#include "../../Engine/Math/Matrix4x4.h"
#include "../../Engine/Math/Vector3.h"

namespace Shooter {

/// <summary>
/// 照準。銃のスコープのような印（輪・十字の4本の目盛り・中心の点）を、自機から一定の距離の、狙う向きに出す。
/// 自機の砲口から照準までを、照準の方へ流れる点線で結び、撃つ向きを分かりやすくする。
/// どれも弾の高さの水平面に置くので、点線は、弾が飛ぶ道筋と重なる。光を受けない、ネオンのピンク
/// </summary>
class Reticle {
public:
	/// <summary>
	/// 部品のモデルを作る
	/// </summary>
	void Initialize(Engine::AssetFactory* assetFactory);

	/// <summary>
	/// 位置と向きを決める（毎フレーム呼ぶ）
	/// </summary>
	/// <param name="origin">点線の始まり（自機の、弾の高さの位置）</param>
	/// <param name="direction">狙う向き（水平、長さ1）</param>
	/// <param name="visible">出すか（狙っていない・倒れたときは false）</param>
	void Update(float deltaTime, const Engine::Vector3& origin, const Engine::Vector3& direction, bool visible);

	void Draw(const Engine::Matrix4x4& viewProjection);

	/// <summary>
	/// 照準の中心（弾の高さ）
	/// </summary>
	[[nodiscard]] const Engine::Vector3& GetCenter() const { return center_; }
	[[nodiscard]] bool IsVisible() const { return visible_; }

private:
	static constexpr int kRingSegments = 24; // 輪を作る、短い箱の数
	static constexpr int kTicks = 4;         // 十字の目盛り
	static constexpr int kMaxDots = 24;      // 点線の点の最大数

	std::array<std::unique_ptr<Engine::Model>, kRingSegments> ring_;
	std::array<std::unique_ptr<Engine::Model>, kTicks> ticks_;
	std::unique_ptr<Engine::Model> centerDot_;
	std::array<std::unique_ptr<Engine::Model>, kMaxDots> dots_;
	int dotCount_ = 0;

	Engine::Vector3 center_ = { 0.0f, 0.0f, 0.0f };
	float phase_ = 0.0f; // 点線を流すための、ずれ
	bool visible_ = false;
};

} // namespace Shooter
