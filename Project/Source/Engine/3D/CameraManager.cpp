#include "CameraManager.h"
#include <algorithm>
#include <cassert>
#include "Input/Input.h"

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

void CameraManager::Initialize(const Input* input) {
	input_ = input;
	slots_.clear();
	freeIndices_.clear();
	activeStack_.clear();

	mainCamera_ = CreateCamera(kMainCameraName);

	debugCamera_ = std::make_unique<DebugCamera>();
	debugCamera_->Initialize(input);
}

void CameraManager::Update() {
	// F1キーで、デバッグカメラを切り替える
	if (input_->GetKeyboard().TriggerKey(DIK_F1)) {
		isDebugCamera_ = !isDebugCamera_;
	}

	// 登録されているすべてのカメラの行列を更新する（どのカメラも、いつでも最新の状態で使えるように）
	for (Slot& slot : slots_) {
		if (slot.camera) {
			slot.camera->Update();
		}
	}
	if (isDebugCamera_) {
		debugCamera_->Update(debugCameraInputEnabled_);
	}
}

CameraHandle CameraManager::CreateCamera(const std::string& name) {
	uint32_t index;
	if (!freeIndices_.empty()) {
		index = freeIndices_.back();
		freeIndices_.pop_back();
	} else {
		index = static_cast<uint32_t>(slots_.size());
		slots_.emplace_back();
	}

	Slot& slot = slots_[index];
	slot.camera = std::make_unique<Camera>();
	slot.camera->Update();
	slot.name = name;
	++slot.generation; // 前にこの場所を使っていたカメラのハンドルとは、別物になる

	return CameraHandle{ index, slot.generation };
}

void CameraManager::RemoveCamera(CameraHandle handle) {
	if (handle == mainCamera_) {
		assert(false && "Main カメラは削除できません");
		return;
	}
	if (GetCamera(handle) == nullptr) {
		return; // 削除済み・無効なハンドルは無視する
	}

	RemoveFromActiveStack(handle);

	Slot& slot = slots_[handle.index];
	slot.camera.reset();
	slot.name.clear();
	freeIndices_.push_back(handle.index);
}

Camera* CameraManager::GetCamera(CameraHandle handle) {
	if (!handle.IsValid() || handle.index >= slots_.size()) {
		return nullptr;
	}
	Slot& slot = slots_[handle.index];
	if (slot.generation != handle.generation) {
		return nullptr;
	}
	return slot.camera.get();
}

const Camera* CameraManager::GetCamera(CameraHandle handle) const {
	return const_cast<CameraManager*>(this)->GetCamera(handle);
}

CameraHandle CameraManager::FindCamera(const std::string& name) const {
	for (uint32_t i = 0; i < slots_.size(); ++i) {
		const Slot& slot = slots_[i];
		if (slot.camera && slot.name == name) {
			return CameraHandle{ i, slot.generation };
		}
	}
	return CameraHandle{};
}

void CameraManager::SetActiveCamera(CameraHandle handle) {
	if (GetCamera(handle) == nullptr) {
		assert(false && "削除済み・無効なカメラは、今のカメラにできません");
		return;
	}
	activeStack_.clear();
	activeStack_.push_back(handle);
}

void CameraManager::PushActiveCamera(CameraHandle handle) {
	if (GetCamera(handle) == nullptr) {
		assert(false && "削除済み・無効なカメラは、今のカメラにできません");
		return;
	}
	activeStack_.push_back(handle);
}

void CameraManager::PopActiveCamera() {
	if (!activeStack_.empty()) {
		activeStack_.pop_back();
	}
}

CameraHandle CameraManager::GetActiveCameraHandle() const {
	return activeStack_.empty() ? mainCamera_ : activeStack_.back();
}

const Camera* CameraManager::GetActiveCamera() const {
	if (isDebugCamera_) {
		return &debugCamera_->GetCamera();
	}
	const Camera* camera = GetCamera(GetActiveCameraHandle());
	return camera ? camera : GetCamera(mainCamera_);
}

void CameraManager::RemoveFromActiveStack(CameraHandle handle) {
	activeStack_.erase(std::remove(activeStack_.begin(), activeStack_.end(), handle), activeStack_.end());
}

#ifdef USE_IMGUI
void CameraManager::DrawImGui() {
	ImGui::Checkbox("Debug Camera (F1)", &isDebugCamera_);

	// 登録されているカメラの一覧（クリックで、今のカメラにする）
	const CameraHandle active = GetActiveCameraHandle();
	if (ImGui::TreeNode("Cameras")) {
		for (uint32_t i = 0; i < slots_.size(); ++i) {
			const Slot& slot = slots_[i];
			if (!slot.camera) {
				continue;
			}
			const CameraHandle handle{ i, slot.generation };
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(slot.name.c_str(), handle == active)) {
				SetActiveCamera(handle);
			}
			ImGui::PopID();
		}
		ImGui::Text("Stack depth: %d", static_cast<int>(activeStack_.size()));
		ImGui::TreePop();
	}
}
#endif

} // namespace Engine
