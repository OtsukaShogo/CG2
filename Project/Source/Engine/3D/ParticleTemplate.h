#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "ParticleEffectMath.h"
#include "Core/BlendMode.h"
#include "Graphics/PrimitiveMesh.h"

namespace Engine {

/// <summary>
/// パーティクルの見た目（グループ1つ分。ParticleManager::CreateParticleGroup で使う）。
/// 形は obj（modelFilePath）→ 基本図形（primitive）→ マネージャの既定の板 の順に、指定があるものを使う
/// </summary>
struct ParticleAppearance {
	std::string textureFilePath = "Resource/circle.png"; //!< 粒に貼るテクスチャ（空なら、モデルのテクスチャか白）
	std::string modelFilePath;                           //!< obj のモデル（空なら使わない）
	std::optional<PrimitiveType> primitive;              //!< 基本図形（obj がないとき。破片の立方体など）
	bool useBillboard = true;                            //!< カメラの方へ向けるか（立体の形は false が自然）
	BlendMode blendMode = BlendMode::kAdd;               //!< 光・火花は加算、煙・破片は通常
	uint32_t capacity = 1024;                            //!< 同時に存在できる粒の最大数
};

/// <summary>
/// 粒1つごとの更新処理（標準の動き StepParticle の後に、毎フレーム呼ばれる）。
/// 位置・速度・color・size などを書き換えて、標準にない動き（らせん・点滅など）を作る。age を lifetime 以上にすると、消える
/// </summary>
using ParticleUpdater = std::function<void(Particle& particle, float deltaTime)>;

/// <summary>
/// パーティクルのテンプレート（見た目 + 出し方の初期値 + 動き）。ただの値なので、コピーして一部を変えて使う。
/// 例: ParticleTemplate t = ParticleTemplates::Debris(); t.appearance.modelFilePath = "Resource/Model/rock.obj";
/// </summary>
struct ParticleTemplate {
	ParticleAppearance appearance; //!< 見た目（グループ）
	EmitSettings emit;             //!< 出し方の初期値（Emit(名前, 位置, 個数) で使う）
	ParticleUpdater updater;       //!< 動きの追加（空なら、標準の動きだけ）
};

} // namespace Engine
