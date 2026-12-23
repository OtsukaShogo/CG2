#pragma once
#include <d3d12.h>
#include <memory>
#include "FeedbackEvent.h"
#include "3D/ParticleEffectMath.h"

namespace Engine {
class Framework;
class ParticleManager;
}

namespace Shooter {

/// <summary>
/// ゲームの演出（パーティクル）を出す。出来事（FeedbackEvent）を受け取り、種類に応じた演出のテンプレート（EffectTemplates）から出し方を作って、
/// ParticleManager の "Effect" グループに出す。粒の更新と描画は、シーンが ParticleManager の Update / Draw で行う
/// </summary>
class EffectManager {
public:
	/// <summary>
	/// 演出に使うパーティクルグループ名
	/// </summary>
	static constexpr const char* kGroupName = "Effect";

	/// <summary>
	/// 演出用のパーティクルグループ（丸いぼかしのテクスチャ・加算ブレンド）を作る
	/// </summary>
	void Initialize(Engine::Framework* framework);

	/// <summary>
	/// パーティクルグループを削除する（シーンの終了時に呼ぶ）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 出来事1件に対する演出を出す（演出がない出来事は、何もしない）
	/// </summary>
	void Handle(const FeedbackEvent& event);

	/// <summary>
	/// すべての粒を消す
	/// </summary>
	void Clear();

	/// <summary>
	/// 今ある粒の数
	/// </summary>
	[[nodiscard]] size_t GetActiveCount() const;

private:
	Engine::ParticleManager* particleMgr_ = nullptr;
};

} // namespace Shooter
