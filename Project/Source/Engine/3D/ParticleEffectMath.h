#pragma once
#include <cstdint>
#include <random>
#include <vector>
#include "Math/Vector3.h"
#include "Math/Vector4.h"
#include "AccelerationField.h"

namespace Engine {

/// <summary>
/// 演出用の粒1つ分の状態（火花・煙・軌跡など）。D3D12に依存しない（計算だけの）データ。
/// 色と大きさは、寿命の進み具合に応じて、開始の値から終了の値へ、直線的に変化する（StepParticle が color / size に入れる）。
/// 更新処理（ParticleUpdater）を差し込むと、StepParticle の後で、位置・速度・color・size などを自由に書き換えられる
/// </summary>
struct Particle {
	Vector3 position = { 0.0f, 0.0f, 0.0f };
	Vector3 velocity = { 0.0f, 0.0f, 0.0f };
	Vector3 acceleration = { 0.0f, 0.0f, 0.0f }; //!< 毎秒の速度の変化（重力など）
	float drag = 0.0f;                           //!< 空気抵抗（毎秒、速度が e^-drag 倍になる。0なら減速しない）
	Vector4 startColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector4 endColor = { 1.0f, 1.0f, 1.0f, 0.0f };
	float startSize = 0.2f;                      //!< 画面上の大きさ（ワールドの長さ）
	float endSize = 0.0f;
	float lifetime = 0.5f;                       //!< 寿命（秒）
	float age = 0.0f;                            //!< 生まれてからの時間（秒。寿命以上にすると、消える）
	Vector3 rotation = { 0.0f, 0.0f, 0.0f };        //!< 回転（ラジアン。ビルボードの板は z（画面上の回転）だけを使う）
	Vector3 angularVelocity = { 0.0f, 0.0f, 0.0f }; //!< 毎秒の回転
	float fadeInRatio = 0.0f;                    //!< 寿命の最初のこの割合のあいだ、透明から濃くなる（0 ならすぐに濃い）
	Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };  //!< 今の色（StepParticle が計算する。描画にはこの値を使う）
	float size = 0.2f;                           //!< 今の大きさ（StepParticle が計算する。描画にはこの値を使う）
};

/// <summary>
/// パーティクルの出し方の設定（ParticleManager::Emit で使う。爆発・火花・被弾など、一度にまとめて出す）
/// </summary>
struct EmitSettings {
	uint32_t count = 10;
	float speedMin = 2.0f;
	float speedMax = 6.0f;
	float lifetimeMin = 0.3f;
	float lifetimeMax = 0.6f;
	float sizeMin = 0.1f;
	float sizeMax = 0.2f;
	float endSizeRatio = 0.0f;                    //!< 終了時の大きさ（開始時に対する割合。1 より大きいと、膨らむ）
	Vector4 startColor = { 1.0f, 1.0f, 1.0f, 1.0f };
	Vector4 endColor = { 1.0f, 1.0f, 1.0f, 0.0f };
	Vector3 direction = { 0.0f, 1.0f, 0.0f };     //!< 飛び散る中心の向き（長さ1でなくてよい）
	float spreadAngle = 3.14159265f;              //!< 中心の向きからの広がり（ラジアン。π で全方向、0 で一直線）
	Vector3 positionJitter = { 0.0f, 0.0f, 0.0f }; //!< 出現位置のばらつき（各軸の最大のずれ）
	Vector3 acceleration = { 0.0f, 0.0f, 0.0f };  //!< 全員にかかる加速度（重力など）
	float drag = 0.0f;
	Vector3 rotationJitter = { 0.0f, 0.0f, 0.0f };     //!< 開始時の回転のばらつき（各軸 ±この値。ビルボードの板は z だけ使う）
	Vector3 angularVelocityMin = { 0.0f, 0.0f, 0.0f }; //!< 毎秒の回転の範囲（各軸、min〜max から選ぶ）
	Vector3 angularVelocityMax = { 0.0f, 0.0f, 0.0f };
	float fadeInRatio = 0.0f;                     //!< 寿命の最初のこの割合のあいだ、透明から濃くなる（煙・キラキラなど）
};

/// <summary>
/// 粒を、経過時間ぶん進める（年齢・速度・位置・回転と、今の色・大きさ）。寿命を超えたら false（消してよい）を返す
/// </summary>
[[nodiscard]] bool StepParticle(Particle& particle, float deltaTime);

/// <summary>
/// 場の影響を与える（粒が場の範囲内にいれば、場の加速度で速度を変える）。StepParticle の前に呼ぶ
/// </summary>
void ApplyField(Particle& particle, const AccelerationField& field, float deltaTime);

/// <summary>
/// 粒の寿命の進み具合（0〜1）
/// </summary>
[[nodiscard]] float ParticleProgress(const Particle& particle);

/// <summary>
/// いまの色（開始と終了の間を、進み具合で補間する。fadeInRatio があれば、最初は透明から濃くする）
/// </summary>
[[nodiscard]] Vector4 ParticleColor(const Particle& particle);

/// <summary>
/// いまの大きさ（開始と終了の間を、進み具合で補間する）
/// </summary>
[[nodiscard]] float ParticleSize(const Particle& particle);

/// <summary>
/// 中心の向き direction から spreadAngle 以内の、ランダムな向き（長さ1）を選ぶ（立体角で一様）。
/// direction がゼロベクトルなら、全方向から選ぶ
/// </summary>
[[nodiscard]] Vector3 RandomDirectionInCone(std::mt19937& random, const Vector3& direction, float spreadAngle);

/// <summary>
/// 設定に従って、粒を burst.count 個作り、out の末尾へ追加する。origin が出現位置の基準になる
/// </summary>
void MakeNewParticles(const EmitSettings& burst, const Vector3& origin, std::mt19937& random, std::vector<Particle>& out);

} // namespace Engine
