#include "DataSceneManager.h"

#include <algorithm>
#include <utility>

#include "Core/DebugUtil.h"
#include "DataSceneList.h"
#include "PlacementScene.h"
#include "SceneManager.h"
#include "UnsavedPlacements.h"

namespace Engine {

namespace {

bool FailWith(std::string* error, const std::string& message) {
	if (error != nullptr) {
		*error = message;
	}
	return false;
}

} // namespace

void DataSceneManager::Initialize(SceneManager* sceneManager, UnsavedPlacements* unsavedPlacements) {
	sceneManager_ = sceneManager;
	unsavedPlacements_ = unsavedPlacements;
	sceneManager_->SetOnSceneFinished([this](std::string& nextSceneName) { ApplyPendingEdit(nextSceneName); });
}

void DataSceneManager::RegisterScenes() {
	for (const std::string& name : DataSceneList::Load()) {
		if (sceneManager_->IsRegistered(name)) {
			continue; // コードのシーンと同じ名前なら、コードのシーンを使う
		}
		sceneManager_->Register<PlacementScene>(name);
		sceneNames_.push_back(name);
	}
}

bool DataSceneManager::IsDataScene(const std::string& name) const {
	return std::find(sceneNames_.begin(), sceneNames_.end(), name) != sceneNames_.end();
}

bool DataSceneManager::Create(const std::string& name, std::string* error) {
	if (!DataSceneList::IsValidName(name)) {
		return FailWith(error, "名前には、英数字と _ - だけを使えます（1〜64文字）");
	}
	if (sceneManager_->IsRegistered(name)) {
		return FailWith(error, "同じ名前のシーンがあります: " + name);
	}
	std::vector<std::string> names = DataSceneList::Load();
	if (std::find(names.begin(), names.end(), name) == names.end()) {
		names.push_back(name);
	}
	if (!DataSceneList::Save(names)) {
		return FailWith(error, std::string("シーンの一覧を保存できませんでした: ") + DataSceneList::kFilePath);
	}
	sceneManager_->Register<PlacementScene>(name);
	sceneNames_.push_back(name);
	return true;
}

bool DataSceneManager::Rename(const std::string& from, const std::string& to, std::string* error) {
	if (!IsDataScene(from)) {
		return FailWith(error, "データだけのシーンではありません（コードのシーンの名前は、コードで変える）: " + from);
	}
	if (from == to) {
		return FailWith(error, "同じ名前です");
	}
	if (!DataSceneList::IsValidName(to)) {
		return FailWith(error, "名前には、英数字と _ - だけを使えます（1〜64文字）");
	}
	if (sceneManager_->IsRegistered(to)) {
		return FailWith(error, "同じ名前のシーンがあります: " + to);
	}
	if (pendingEdit_.kind != PendingEdit::Kind::kNone) {
		return FailWith(error, "前の操作が、まだ終わっていません（次のフレームで、もう一度）");
	}
	if (from == sceneManager_->GetCurrentSceneName()) {
		// 今のシーン: シーンを終えてから名前を変え、新しい名前で作り直す
		pendingEdit_ = { PendingEdit::Kind::kRename, from, to };
		sceneManager_->RestartCurrentSceneAs(to);
		return true;
	}
	return ApplyRename(from, to, error);
}

bool DataSceneManager::Delete(const std::string& name, std::string* error) {
	if (!IsDataScene(name)) {
		return FailWith(error, "データだけのシーンではありません（コードのシーンは、消せません）: " + name);
	}
	if (pendingEdit_.kind != PendingEdit::Kind::kNone) {
		return FailWith(error, "前の操作が、まだ終わっていません（次のフレームで、もう一度）");
	}
	if (name == sceneManager_->GetCurrentSceneName() || name == sceneManager_->GetPendingSceneName()) {
		// 今のシーン: ほかのシーンに切り替えてから消す
		const std::vector<std::string>& all = sceneManager_->GetSceneNames();
		auto fallback = std::find_if(all.begin(), all.end(), [&name](const std::string& other) { return other != name; });
		if (fallback == all.end()) {
			return FailWith(error, "ほかのシーンがないので、消せません");
		}
		pendingEdit_ = { PendingEdit::Kind::kDelete, name, "" };
		sceneManager_->ChangeScene(*fallback);
		return true;
	}
	return ApplyDelete(name, error);
}

void DataSceneManager::ApplyPendingEdit(std::string& nextSceneName) {
	if (pendingEdit_.kind == PendingEdit::Kind::kNone) {
		return;
	}
	const PendingEdit edit = std::exchange(pendingEdit_, PendingEdit{});
	std::string error;
	const bool succeeded = edit.kind == PendingEdit::Kind::kRename ? ApplyRename(edit.from, edit.to, &error) : ApplyDelete(edit.from, &error);
	if (succeeded) {
		return;
	}
	DebugUtil::Log("[DataSceneManager] " + error + "\n");
	if (edit.kind == PendingEdit::Kind::kRename && nextSceneName == edit.to) {
		nextSceneName = edit.from; // 名前を変えられなかった: 元の名前で作り直す
	}
}

bool DataSceneManager::ApplyRename(const std::string& from, const std::string& to, std::string* error) {
	if (!DataSceneList::Rename(from, to, error)) {
		return false;
	}
	sceneManager_->RenameRegistration(from, to);
	std::replace(sceneNames_.begin(), sceneNames_.end(), from, to);
	unsavedPlacements_->Rename(from, to); // 保存していない置いた物も、新しい名前で持つ
	return true;
}

bool DataSceneManager::ApplyDelete(const std::string& name, std::string* error) {
	if (!DataSceneList::Remove(name, error)) {
		return false;
	}
	sceneManager_->Unregister(name);
	std::erase(sceneNames_, name);
	unsavedPlacements_->Remove(name);
	return true;
}

} // namespace Engine
