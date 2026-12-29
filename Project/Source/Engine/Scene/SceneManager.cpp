#include "SceneManager.h"

#include <cassert>

#include "Core/Framework.h"
#include "Editor/EditorManager.h"
#include "ScenePlacement.h"
#include "PlacementScene.h"
#include "DataSceneList.h"
#include "Core/DebugUtil.h"
#include <algorithm>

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

SceneManager::~SceneManager() = default;

void SceneManager::Initialize(Framework* framework) {
	framework_ = framework;
}

void SceneManager::Register(const std::string& name, SceneFactory factory) {
	if (!factories_.contains(name)) {
		sceneNames_.push_back(name);
	}
	factories_[name] = std::move(factory);
}

bool SceneManager::IsDataScene(const std::string& name) const {
	return std::find(dataScenes_.begin(), dataScenes_.end(), name) != dataScenes_.end();
}

void SceneManager::RegisterDataScenes() {
	for (const std::string& name : DataSceneList::Load()) {
		if (IsRegistered(name)) {
			continue; // コードのシーンと同じ名前なら、コードのシーンを使う
		}
		Register<PlacementScene>(name);
		dataScenes_.push_back(name);
	}
}

bool SceneManager::CreateDataScene(const std::string& name, std::string* error) {
	auto fail = [error](const std::string& message) {
		if (error != nullptr) {
			*error = message;
		}
		return false;
	};
	if (!DataSceneList::IsValidName(name)) {
		return fail("名前には、英数字と _ - だけを使えます（1〜64文字）");
	}
	if (IsRegistered(name)) {
		return fail("同じ名前のシーンがあります: " + name);
	}
	std::vector<std::string> names = DataSceneList::Load();
	if (std::find(names.begin(), names.end(), name) == names.end()) {
		names.push_back(name);
	}
	if (!DataSceneList::Save(names)) {
		return fail(std::string("シーンの一覧を保存できませんでした: ") + DataSceneList::kFilePath);
	}
	Register<PlacementScene>(name);
	dataScenes_.push_back(name);
	return true;
}

namespace {

bool FailWith(std::string* error, const std::string& message) {
	if (error != nullptr) {
		*error = message;
	}
	return false;
}

} // namespace

bool SceneManager::RenameDataScene(const std::string& from, const std::string& to, std::string* error) {
	if (!IsDataScene(from)) {
		return FailWith(error, "データだけのシーンではありません（コードのシーンの名前は、コードで変える）: " + from);
	}
	if (from == to) {
		return FailWith(error, "同じ名前です");
	}
	if (!DataSceneList::IsValidName(to)) {
		return FailWith(error, "名前には、英数字と _ - だけを使えます（1〜64文字）");
	}
	if (IsRegistered(to)) {
		return FailWith(error, "同じ名前のシーンがあります: " + to);
	}
	if (pendingEdit_.kind != PendingSceneEdit::Kind::kNone) {
		return FailWith(error, "前の操作が、まだ終わっていません（次のフレームで、もう一度）");
	}
	if (from == currentSceneName_) {
		// 今のシーン: シーンを終えてから名前を変え、新しい名前で作り直す
		pendingEdit_ = { PendingSceneEdit::Kind::kRename, from, to };
		nextSceneName_ = to;
		return true;
	}
	return ApplyRename(from, to, error);
}

bool SceneManager::DeleteDataScene(const std::string& name, std::string* error) {
	if (!IsDataScene(name)) {
		return FailWith(error, "データだけのシーンではありません（コードのシーンは、消せません）: " + name);
	}
	if (pendingEdit_.kind != PendingSceneEdit::Kind::kNone) {
		return FailWith(error, "前の操作が、まだ終わっていません（次のフレームで、もう一度）");
	}
	if (name == currentSceneName_ || name == nextSceneName_) {
		// 今のシーン: ほかのシーンに切り替えてから消す
		std::string fallback;
		for (const std::string& other : sceneNames_) {
			if (other != name) {
				fallback = other;
				break;
			}
		}
		if (fallback.empty()) {
			return FailWith(error, "ほかのシーンがないので、消せません");
		}
		pendingEdit_ = { PendingSceneEdit::Kind::kDelete, name, "" };
		nextSceneName_ = fallback;
		return true;
	}
	return ApplyDelete(name, error);
}

bool SceneManager::ApplyRename(const std::string& from, const std::string& to, std::string* error) {
	if (!DataSceneList::Rename(from, to, error)) {
		return false;
	}
	// 登録も付け替える（一覧の並びの位置は、そのまま）
	factories_.erase(from);
	factories_[to] = []() { return std::make_unique<PlacementScene>(); };
	std::replace(sceneNames_.begin(), sceneNames_.end(), from, to);
	std::replace(dataScenes_.begin(), dataScenes_.end(), from, to);
	// 保存していない置いた物も、新しい名前で持つ
	if (auto unsaved = unsavedPlacements_.find(from); unsaved != unsavedPlacements_.end()) {
		std::string text = std::move(unsaved->second);
		unsavedPlacements_.erase(unsaved);
		unsavedPlacements_[to] = std::move(text);
	}
	return true;
}

bool SceneManager::ApplyDelete(const std::string& name, std::string* error) {
	if (!DataSceneList::Remove(name, error)) {
		return false;
	}
	factories_.erase(name);
	std::erase(sceneNames_, name);
	std::erase(dataScenes_, name);
	unsavedPlacements_.erase(name);
	return true;
}

void SceneManager::DiscardUnsavedPlacements() {
	unsavedPlacements_.clear();
	discardPlacementOnFinalize_ = true;
}

std::vector<std::string> SceneManager::GetOtherUnsavedPlacementScenes() const {
	std::vector<std::string> names;
	for (const std::string& name : sceneNames_) {
		if (name != currentSceneName_ && unsavedPlacements_.contains(name)) {
			names.push_back(name);
		}
	}
	return names;
}

void SceneManager::ChangeScene(const std::string& name) {
	// 未登録のシーン名は即座に気付けるよう、要求時点で検証する
	assert(factories_.contains(name));
	nextSceneName_ = name;
}

void SceneManager::ApplyPendingChange() {
	if (nextSceneName_.empty()) {
		return;
	}

	// Initialize中に再度ChangeScene()された場合に備え、要求を先に取り出しておく
	std::string name = std::move(nextSceneName_);
	nextSceneName_.clear();

	Finalize();

	// 今のシーンの名前を変える・消す（シーンを終えた後）
	if (pendingEdit_.kind != PendingSceneEdit::Kind::kNone) {
		const PendingSceneEdit edit = std::move(pendingEdit_);
		pendingEdit_ = PendingSceneEdit{};
		std::string error;
		const bool ok = edit.kind == PendingSceneEdit::Kind::kRename ? ApplyRename(edit.from, edit.to, &error) : ApplyDelete(edit.from, &error);
		if (!ok) {
			DebugUtil::Log("[SceneManager] " + error + "\n");
			if (edit.kind == PendingSceneEdit::Kind::kRename && name == edit.to) {
				name = edit.from; // 名前を変えられなかった: 元の名前で作り直す
			}
		}
	}
	if (!IsRegistered(name)) {
		// 切り替え先が、ない（消した・名前を変えた）: 登録した順で最初のシーンにする
		if (sceneNames_.empty()) {
			return;
		}
		name = sceneNames_.front();
	}

	currentScene_ = factories_.at(name)();
	currentScene_->framework_ = framework_;
	currentScene_->sceneManager_ = this;
	currentSceneName_ = name;

	// エディタで置いた物を作る（シーンの Initialize から、FindPlacedObject で使えるように、先に）
	EditorManager* editor = framework_->GetEditor();
	auto unsaved = unsavedPlacements_.find(name);
	const PlaceableContext context{ framework_->GetAssetFactory(), framework_ };
	currentScene_->placement_->Initialize(&framework_->GetPlaceableRegistry(), context, &editor->GetOutliner(), name,
		unsaved != unsavedPlacements_.end() ? &unsaved->second : nullptr);
	if (unsaved != unsavedPlacements_.end()) {
		unsavedPlacements_.erase(unsaved);
	}
	editor->SetPlacement(currentScene_->placement_.get());

	currentScene_->Initialize();
}

void SceneManager::Update() {
	if (currentScene_) {
		currentScene_->Update();
	}
}

void SceneManager::DrawImGui() {
	if (currentScene_) {
		currentScene_->DrawImGui();
	}
}

void SceneManager::Draw(ID3D12GraphicsCommandList* commandList) {
	if (currentScene_) {
		currentScene_->Draw(commandList);
	}
}

void SceneManager::Finalize() {
	if (currentScene_) {
		currentScene_->editorEntries_.clear(); // エディタから外す（登録したものを、シーンが解放する前に）
		framework_->GetEditor()->SetPlacement(nullptr);
		currentScene_->Finalize();
		if (currentScene_->placement_->HasUnsavedChanges() && !discardPlacementOnFinalize_) {
			unsavedPlacements_[currentSceneName_] = currentScene_->placement_->ToText(); // 保存していない配置は、また入ったときに戻す
		}
		discardPlacementOnFinalize_ = false;
		currentScene_->placement_->Finalize(); // 置いた物を消す（シーンの Finalize の後。Finalize の中では、まだ使える）
		currentScene_.reset();
	}
	currentSceneName_.clear();
}

} // namespace Engine
