#include "Scene.h"

#include <cassert>

#include "Core/Framework.h"
#include "Editor/EditorManager.h"
#include "SceneManager.h"
#include "ScenePlacement.h"

namespace Engine {

void Scene::ChangeScene(const std::string& name) {
	assert(sceneManager_);
	sceneManager_->ChangeScene(name);
}

Scene::Scene() : placement_(std::make_unique<ScenePlacement>()) {}

Scene::~Scene() = default;

void Scene::DrawPlacedObjects() {
	placement_->Draw();
}

void Scene::UpdatePlacedObjects() {
	assert(framework_);
	placement_->Update(framework_->GetDeltaTime());
}

ScenePlacement& Scene::GetPlacement() {
	return *placement_;
}

PlacedObject* Scene::FindPlacedObject(const std::string& name) {
	return placement_->Find(name);
}

std::vector<PlacedObject*> Scene::GetAllPlacedObjects() const {
	return placement_->GetObjects();
}

void Scene::AddToEditor(const std::string& name, IInspectable* target, const std::string& folder) {
	assert(framework_);
	if (target == nullptr) {
		return;
	}
	editorEntries_.emplace_back(target, framework_->GetEditor()->GetOutliner().Add(name, target, folder));
}

void Scene::RemoveFromEditor(const IInspectable* target) {
	std::erase_if(editorEntries_, [target](const auto& entry) { return entry.first == target; }); // ハンドルが消えると、外れる
}

} // namespace Engine
