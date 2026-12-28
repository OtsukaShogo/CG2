#include "ParticleEmitter.h"
#include <cassert>
#include "ParticleManager.h"
#include "Math/TransformMatrix.h"
#include "Editor/InspectorUtil.h"
#include "Serialization/Json.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

void ParticleEmitter::Initialize(ParticleManager* manager, const std::string& groupName) {
	assert(manager != nullptr);
	manager_ = manager;
	groupName_ = groupName;
	frequencyTime_ = 0.0f;
}

void ParticleEmitter::Update(float deltaTime) {
	if (frequency_ <= 0.0f) {
		return;
	}
	// 発生頻度の時刻を進め、頻度より大きくなったら発生させる（フレームが重くても、出す数がずれないよう、超えた分は持ち越す）
	frequencyTime_ += deltaTime;
	while (frequencyTime_ >= frequency_) {
		Emit();
		frequencyTime_ -= frequency_;
	}
}

void ParticleEmitter::Emit() {
	if (emitSettings_) {
		// このエミッタだけの出し方で出す（数は count）
		EmitSettings settings = *emitSettings_;
		settings.count = count_;
		manager_->Emit(groupName_, position_, settings);
	} else {
		// グループの「出し方の初期値」で出す
		manager_->Emit(groupName_, position_, count_);
	}
}

void ParticleEmitter::OnInspect(InspectorFields& fields) {
	fields.Text(("Group: " + groupName_).c_str());
	fields.Position("Position", position_);
	int count = static_cast<int>(count_);
	fields.Int("Count", count, 0, 100000);
	count_ = static_cast<uint32_t>(count);
	fields.Float("Frequency", frequency_, 0.005f, 0.0f, 10.0f, "%.3f s");
	if (fields.Button("Emit")) {
		Emit();
	}
}

} // namespace Engine
