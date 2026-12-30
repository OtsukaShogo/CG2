#include "SceneManager.h"

#include <algorithm>
#include <cassert>
#include <optional>

#include "Core/DebugUtil.h"
#include "Core/Framework.h"
#include "Editor/EditorManager.h"
#include "ScenePlacement.h"
#include "UnsavedPlacements.h"

namespace Engine {

SceneManager::~SceneManager() = default;

void SceneManager::Initialize(Framework* framework, UnsavedPlacements* unsavedPlacements) {
	framework_ = framework;
	unsavedPlacements_ = unsavedPlacements;
}

void SceneManager::Register(const std::string& name, SceneFactory factory) {
	if (!factories_.contains(name)) {
		sceneNames_.push_back(name);
	}
	factories_[name] = std::move(factory);
}

void SceneManager::Unregister(const std::string& name) {
	factories_.erase(name);
	std::erase(sceneNames_, name);
}

void SceneManager::RenameRegistration(const std::string& from, const std::string& to) {
	auto found = factories_.find(from);
	if (found == factories_.end() || from == to) {
		return;
	}
	SceneFactory factory = std::move(found->second);
	factories_.erase(found);
	factories_[to] = std::move(factory);
	std::replace(sceneNames_.begin(), sceneNames_.end(), from, to);
}

void SceneManager::ChangeScene(const std::string& name) {
	// 未登録のシーン名は即座に気付けるよう、要求時点で検証する（assert の効かない Release でも、ログに残す）
	if (!IsRegistered(name)) {
		DebugUtil::Log("[SceneManager] 登録されていないシーンへの切り替えです（名前の打ち間違い？）: " + name + "\n");
		assert(false && "登録されていないシーン名です");
	}
	nextSceneName_ = name;
}

void SceneManager::RestartCurrentSceneAs(const std::string& newName) {
	nextSceneName_ = newName;
}

void SceneManager::ApplyPendingChange() {
	if (nextSceneName_.empty()) {
		return;
	}

	// Initialize中に再度ChangeScene()された場合に備え、要求を先に取り出しておく
	std::string name = std::move(nextSceneName_);
	nextSceneName_.clear();

	Finalize();

	// シーンがない間に行う処理（今のシーンの名前を変える・消すなど。切り替え先の名前を、変えることがある）
	if (onSceneFinished_) {
		onSceneFinished_(name);
	}
	if (!IsRegistered(name)) {
		// 切り替え先が、ない（消した・名前を変えた）: 登録した順で最初のシーンにする
		if (sceneNames_.empty()) {
			return;
		}
		DebugUtil::Log("[SceneManager] シーン「" + name + "」がないので、「" + sceneNames_.front() + "」に切り替えます\n");
		name = sceneNames_.front();
	}

	currentScene_ = factories_.at(name)();
	currentScene_->framework_ = framework_;
	currentScene_->sceneManager_ = this;
	currentSceneName_ = name;

	// エディタで置いた物を作る（シーンの Initialize から、FindPlacedObject で使えるように、先に）
	EditorManager* editor = framework_->GetEditor();
	const std::optional<std::string> unsaved = unsavedPlacements_->Take(name); // 保存せずに出ていれば、その状態に戻す
	const PlaceableContext context{ framework_->GetAssetFactory(), framework_ };
	currentScene_->placement_->Initialize(&framework_->GetPlaceableRegistry(), context, &editor->GetOutliner(), name,
		unsaved ? &*unsaved : nullptr);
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

void SceneManager::DrawPlacedDebug() {
	if (currentScene_) {
		currentScene_->placement_->DrawDebug();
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
		unsavedPlacements_->StoreOnSceneEnd(currentSceneName_, *currentScene_->placement_); // 保存していない配置は、また入ったときに戻す
		currentScene_->placement_->Finalize(); // 置いた物を消す（シーンの Finalize の後。Finalize の中では、まだ使える）
		currentScene_.reset();
	}
	currentSceneName_.clear();
}

} // namespace Engine
