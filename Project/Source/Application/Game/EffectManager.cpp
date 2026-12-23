#include "EffectManager.h"
#include "FeedbackSpec.h"
#include "3D/ParticleManager.h"
#include "Core/Framework.h"

using namespace Engine;

namespace Shooter {

void EffectManager::Initialize(Framework* framework) {
	particleMgr_ = framework->GetParticleManager();
	// すべての演出で、1つのグループを共有する（丸いぼかし・加算。出し方は、演出ごとのテンプレート）
	particleMgr_->CreateParticleGroup(kGroupName, GetEffectAppearance());
}

void EffectManager::Finalize() {
	if (particleMgr_) {
		particleMgr_->RemoveParticleGroup(kGroupName);
		particleMgr_ = nullptr;
	}
}

void EffectManager::Handle(const FeedbackEvent& event) {
	const FeedbackSpec spec = GetFeedbackSpec(event.type);
	if (spec.effect == EffectId::kNone) {
		return;
	}
	EmitSettings settings = MakeBurst(spec.effect, event.direction, event.level);
	settings.sizeMin *= event.scale; // 弾の周りの光は、弾の大きさに合わせる
	settings.sizeMax *= event.scale;
	particleMgr_->Emit(kGroupName, event.position, settings);
}

void EffectManager::Clear() {
	if (particleMgr_) {
		particleMgr_->ClearParticles(kGroupName);
	}
}

size_t EffectManager::GetActiveCount() const {
	return particleMgr_ ? particleMgr_->GetParticleCount(kGroupName) : 0;
}

} // namespace Shooter
