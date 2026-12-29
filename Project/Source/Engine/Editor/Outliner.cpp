#include "Outliner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <fstream>
#include <sstream>
#include <utility>

#include "Inspectable.h"
#include "Core/DebugUtil.h"
#include "Math/TransformMatrix.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

namespace {

constexpr int kFileVersion = 1;

// 視線と、軸に平行な箱との交差（スラブ法）。当たれば、視線の上の距離（向きの長さを1とした倍率）を返す
bool IntersectRayBox(const Vector3& origin, const Vector3& direction, const Vector3& boxMin, const Vector3& boxMax, float* outT) {
	float tMin = 0.0f;
	float tMax = (std::numeric_limits<float>::max)();
	const float o[3] = { origin.x, origin.y, origin.z };
	const float d[3] = { direction.x, direction.y, direction.z };
	const float lo[3] = { boxMin.x, boxMin.y, boxMin.z };
	const float hi[3] = { boxMax.x, boxMax.y, boxMax.z };
	for (int axis = 0; axis < 3; ++axis) {
		if (std::fabs(d[axis]) < 1e-8f) {
			if (o[axis] < lo[axis] || o[axis] > hi[axis]) {
				return false; // この軸に平行で、箱の外を通る
			}
			continue;
		}
		float t1 = (lo[axis] - o[axis]) / d[axis];
		float t2 = (hi[axis] - o[axis]) / d[axis];
		if (t1 > t2) {
			std::swap(t1, t2);
		}
		tMin = (std::max)(tMin, t1);
		tMax = (std::min)(tMax, t2);
		if (tMin > tMax) {
			return false;
		}
	}
	*outT = tMin;
	return true;
}

// オブジェクトから、1つのメンバーを除いたものを作る（JsonValue には削除がないため）
JsonValue WithoutKey(const JsonValue& object, const std::string& key) {
	JsonValue result = JsonValue::MakeObject();
	for (size_t i = 0; i < object.Size(); ++i) {
		if (object.KeyAt(i) != key) {
			result.Set(object.KeyAt(i), object.ValueAt(i));
		}
	}
	return result;
}

} // namespace

// ===== OutlinerHandle =====

OutlinerHandle::OutlinerHandle(OutlinerHandle&& other) noexcept
	: owner_(std::exchange(other.owner_, nullptr)), id_(std::exchange(other.id_, 0)) {}

OutlinerHandle& OutlinerHandle::operator=(OutlinerHandle&& other) noexcept {
	if (this != &other) {
		Reset();
		owner_ = std::exchange(other.owner_, nullptr);
		id_ = std::exchange(other.id_, 0);
	}
	return *this;
}

void OutlinerHandle::Reset() {
	if (owner_ != nullptr) {
		owner_->Remove(id_);
		owner_ = nullptr;
		id_ = 0;
	}
}

// ===== Outliner =====

OutlinerHandle Outliner::Add(const std::string& name, IInspectable* target, const std::string& folder, std::function<void()> onEdited) {
	if (target == nullptr) {
		return OutlinerHandle{};
	}
	Entry entry;
	entry.id = nextId_++;
	entry.name = name;
	entry.folder = folder;
	entry.scene = currentScene_.empty() ? std::string(kGlobalSceneName) : currentScene_;
	entry.key = MakeUniqueKey(entry.scene, folder.empty() ? name : folder + "/" + name);
	entry.target = target;

	// コードで決めた値を覚えておき、保存した上書きがあれば、その上から戻す
	entry.defaults = JsonValue::MakeObject();
	target->SaveOverride(entry.defaults);
	entry.onEdited = std::move(onEdited);
	entry.overridden = ApplyStored(entry);

	const uint32_t id = entry.id;
	const bool reselect = !reselectKey_.empty() && reselectKey_ == entry.scene + "/" + entry.key;
	entries_.push_back(std::move(entry));
	// シーンを作り直す前に選んでいたもの（消して、元に戻すで登録し直したものも）なら、また選ぶ
	if (reselect) {
		SelectId(id, false);
	}
	return OutlinerHandle(this, id);
}

void Outliner::Remove(uint32_t id, bool keepHistory) {
	if (pending_.active && pending_.Contains(id)) {
		CommitPendingEdit(); // 操作中だったものは、ここまでを記録する（外す前に）
	}
	std::string scene;
	std::string key;
	for (auto it = entries_.begin(); it != entries_.end(); ++it) {
		if (it->id == id) {
			scene = it->scene;
			key = it->key;
			if (selectedId_ == id) {
				reselectKey_ = it->scene + "/" + it->key;
			}
			entries_.erase(it);
			break;
		}
	}
	Deselect(id);
	if (lastClickedId_ == id) {
		lastClickedId_ = 0;
	}
	if (keepHistory || key.empty()) {
		return;
	}

	// 外れたものの操作は、元に戻せなくなるので、履歴から除く
	EraseHistoryItems([&](const StepItem& item) { return item.scene == scene && item.key == key; });
}

void Outliner::ResetKeepingHistory(OutlinerHandle& handle) {
	if (handle.owner_ == this) {
		Remove(handle.id_, true);
		handle.owner_ = nullptr;
		handle.id_ = 0;
	} else {
		handle.Reset();
	}
}

void Outliner::ForgetHistory(const void* owner, const std::string& scene, const std::string& keyPrefix) {
	auto ownedAction = [owner](const UndoStep& step) { return step.undoAction && step.owner == owner; };
	std::erase_if(undoSteps_, ownedAction);
	std::erase_if(redoSteps_, ownedAction);
	EraseHistoryItems([&](const StepItem& item) { return item.scene == scene && item.key.rfind(keyPrefix, 0) == 0; });
}

void Outliner::EraseHistoryItems(const std::function<bool(const StepItem&)>& predicate) {
	for (std::vector<UndoStep>* steps : { &undoSteps_, &redoSteps_ }) {
		for (UndoStep& step : *steps) {
			std::erase_if(step.items, predicate);
		}
		std::erase_if(*steps, [](const UndoStep& step) { return !step.undoAction && step.items.empty(); });
	}
}

void Outliner::PushAction(const std::string& label, std::function<void()> undo, std::function<void()> redo, const void* owner) {
	if (applyingHistory_) {
		return; // 元に戻す・やり直しの中でした操作は、記録しない
	}
	CommitPendingEdit();
	UndoStep step;
	step.label = label;
	step.undoAction = std::move(undo);
	step.redoAction = std::move(redo);
	step.owner = owner;
	PushUndoStep(std::move(step));
}

Outliner::StepItem Outliner::MakeItem(const Entry& entry) {
	StepItem item;
	item.scene = entry.scene;
	item.key = entry.key;
	return item;
}

bool Outliner::RenameEntry(const IInspectable* target, const std::string& newName) {
	Entry* entry = FindEntry(target);
	if (entry == nullptr || newName.empty() || newName == entry->name) {
		return false;
	}
	CommitPendingEdit();
	const std::string oldKey = entry->key;
	entry->name = newName;
	entry->key = "";
	entry->key = MakeUniqueKey(entry->scene, entry->folder.empty() ? newName : entry->folder + "/" + newName);
	// 元に戻すの履歴も、新しい保存名に付け替える（同じものの操作として、続けて戻せるように）
	for (std::vector<UndoStep>* steps : { &undoSteps_, &redoSteps_ }) {
		for (UndoStep& step : *steps) {
			for (StepItem& item : step.items) {
				if (item.scene == entry->scene && item.key == oldKey) {
					item.key = entry->key;
				}
			}
		}
	}
	if (reselectKey_ == entry->scene + "/" + oldKey) {
		reselectKey_ = entry->scene + "/" + entry->key;
	}
	if (renameEntryId_ == entry->id) {
		renameEntryId_ = 0; // 名前の入力欄を、新しい名前で作り直す
	}
	return true;
}

void Outliner::SetCurrentScene(const std::string& sceneName) {
	currentScene_ = sceneName;
	GetSceneOverrides(sceneName); // まだ読んでいなければ、ここでファイルを読む
}

std::string Outliner::GetOverrideFilePath(const std::string& sceneName) {
	return std::string(kDataDirectory) + sceneName + ".json";
}

Outliner::SceneOverrides& Outliner::GetSceneOverrides(const std::string& sceneName) {
	auto found = scenes_.find(sceneName);
	if (found != scenes_.end()) {
		return found->second;
	}

	// 初めてのシーン: ファイルを読む（なければ、上書きなし）
	SceneOverrides& overrides = scenes_[sceneName];
	const std::string path = GetOverrideFilePath(sceneName);
	std::ifstream file(std::filesystem::path(path), std::ios::binary);
	if (!file) {
		return overrides;
	}
	std::stringstream buffer;
	buffer << file.rdbuf();
	overrides.fileText = buffer.str();
	const JsonParseResult parsed = ParseJson(overrides.fileText);
	const JsonValue* objects = parsed.ok ? parsed.value.Find("objects") : nullptr;
	if (objects == nullptr || !objects->IsObject()) {
		overrides.readOnly = true;
		DebugUtil::Log("[Outliner] cannot read " + path + (parsed.ok ? std::string(": no \"objects\"") : ": " + parsed.error) + "\n");
		return overrides;
	}
	overrides.objects = *objects;
	return overrides;
}

std::string Outliner::MakeUniqueKey(const std::string& scene, const std::string& baseKey) const {
	auto used = [&](const std::string& key) {
		for (const Entry& entry : entries_) {
			if (entry.scene == scene && entry.key == key) {
				return true;
			}
		}
		return false;
	};
	if (!used(baseKey)) {
		return baseKey;
	}
	for (int n = 2;; ++n) {
		std::string key = baseKey + "#" + std::to_string(n);
		if (!used(key)) {
			return key;
		}
	}
}

Outliner::Entry* Outliner::FindEntry(const std::string& scene, const std::string& key) {
	for (Entry& entry : entries_) {
		if (entry.scene == scene && entry.key == key) {
			return &entry;
		}
	}
	return nullptr;
}

Outliner::Entry* Outliner::FindEntry(uint32_t id) {
	for (Entry& entry : entries_) {
		if (entry.id == id) {
			return &entry;
		}
	}
	return nullptr;
}

Outliner::Entry* Outliner::FindEntry(const IInspectable* target) {
	for (Entry& entry : entries_) {
		if (entry.target == target) {
			return &entry;
		}
	}
	return nullptr;
}

IInspectable* Outliner::GetSelected() const {
	for (const Entry& entry : entries_) {
		if (entry.id == selectedId_) {
			return entry.target;
		}
	}
	return nullptr;
}

std::vector<IInspectable*> Outliner::GetSelection() const {
	std::vector<IInspectable*> result;
	for (uint32_t id : selection_) {
		for (const Entry& entry : entries_) {
			if (entry.id == id) {
				result.push_back(entry.target);
				break;
			}
		}
	}
	return result;
}

bool Outliner::IsSelected(const IInspectable* target) const {
	for (const Entry& entry : entries_) {
		if (entry.target == target) {
			return std::find(selection_.begin(), selection_.end(), entry.id) != selection_.end();
		}
	}
	return false;
}

void Outliner::SelectId(uint32_t id, bool additive) {
	if (!additive) {
		selection_.clear();
	}
	std::erase(selection_, id);
	if (id != 0) {
		selection_.push_back(id);
	}
	selectedId_ = selection_.empty() ? 0 : selection_.back();
	reselectKey_.clear();
}

void Outliner::SelectWhere(const std::function<bool(const InspectorBounds&)>& inside, bool additive) {
	if (!additive) {
		ClearSelection();
	}
	for (const Entry& entry : entries_) {
		const std::optional<InspectorBounds> bounds = entry.target->GetInspectorBounds();
		if (bounds && inside(*bounds)) {
			SelectId(entry.id, true);
		}
	}
}

void Outliner::SelectAll(bool onlyWithBounds) {
	const uint32_t primary = selectedId_; // 詳細パネルに出しているものは、そのまま
	for (const Entry& entry : entries_) {
		if (!onlyWithBounds || entry.target->GetInspectorBounds()) {
			SelectId(entry.id, true);
		}
	}
	if (primary != 0 && std::find(selection_.begin(), selection_.end(), primary) != selection_.end()) {
		SelectId(primary, true); // 最後に回して、詳細パネルに出すものにする
	}
}

void Outliner::Deselect(uint32_t id) {
	std::erase(selection_, id);
	selectedId_ = selection_.empty() ? 0 : selection_.back();
}

void Outliner::ClearSelection() {
	selection_.clear();
	selectedId_ = 0;
	reselectKey_.clear();
}

void Outliner::AddToSelection(const IInspectable* target) {
	if (const Entry* entry = FindEntry(target)) {
		SelectId(entry->id, true);
	}
}

void Outliner::ToggleSelected(const IInspectable* target) {
	const Entry* entry = FindEntry(target);
	if (entry == nullptr) {
		return;
	}
	if (std::find(selection_.begin(), selection_.end(), entry->id) != selection_.end()) {
		Deselect(entry->id);
	} else {
		SelectId(entry->id, true);
	}
}

void Outliner::SetSelection(const std::vector<const IInspectable*>& targets) {
	ClearSelection();
	for (const IInspectable* target : targets) {
		AddToSelection(target);
	}
}

void Outliner::SetSelected(const IInspectable* target) {
	const Entry* entry = FindEntry(target);
	if (entry == nullptr) {
		ClearSelection();
		return;
	}
	SelectId(entry->id, false);
}

bool Outliner::PickByRay(const Vector3& origin, const Vector3& direction, bool additive) {
	uint32_t bestId = 0;
	float bestT = (std::numeric_limits<float>::max)();
	for (const Entry& entry : entries_) {
		const std::optional<InspectorBounds> bounds = entry.target->GetInspectorBounds();
		if (!bounds) {
			continue;
		}
		// 視線を、箱のローカル空間へ移して調べる（向きは正規化しないので、距離 t はワールド空間と同じ値になる）
		const Matrix4x4 inverse = Inverse(bounds->world);
		const Vector3 localOrigin = Transform(origin, inverse);
		const Vector3 localDirection = TransformNormal(direction, inverse);
		float t = 0.0f;
		if (IntersectRayBox(localOrigin, localDirection, bounds->min, bounds->max, &t) && t < bestT) {
			bestT = t;
			bestId = entry.id;
		}
	}
	if (additive) {
		// Ctrl+クリック: 当たったものを、足す・外す
		if (bestId != 0) {
			if (std::find(selection_.begin(), selection_.end(), bestId) != selection_.end()) {
				Deselect(bestId);
			} else {
				SelectId(bestId, true);
			}
		}
		return bestId != 0;
	}
	if (bestId == 0) {
		ClearSelection();
	} else {
		SelectId(bestId, false);
	}
	return bestId != 0;
}

// ===== 元に戻す・やり直し =====

JsonValue Outliner::Snapshot(const Entry& entry) {
	JsonValue values = JsonValue::MakeObject();
	entry.target->SaveOverride(values);
	return values;
}

void Outliner::BeginEdit(const std::vector<const Entry*>& entries, std::vector<JsonValue> before, const std::string& label) {
	// 同じものを操作中（ドラッグ中）: 最初の値のまま
	if (pending_.active && pending_.items.size() == entries.size()) {
		bool same = true;
		for (const Entry* entry : entries) {
			same = same && pending_.Contains(entry->id);
		}
		if (same) {
			return;
		}
	}
	CommitPendingEdit(); // 別のものの操作が残っていれば、先に記録する
	pending_.active = true;
	pending_.label = label;
	pending_.items.clear();
	for (size_t i = 0; i < entries.size(); ++i) {
		PendingItem item;
		item.entryId = entries[i]->id;
		item.before = std::move(before[i]);
		item.overriddenBefore = entries[i]->overridden;
		pending_.items.push_back(std::move(item));
	}
}

void Outliner::BeginSelectedEdit(const char* action) {
	std::vector<const Entry*> entries;
	for (uint32_t id : selection_) {
		if (const Entry* entry = FindEntry(id)) {
			entries.push_back(entry);
		}
	}
	if (entries.empty()) {
		return;
	}
	// ドラッグ中（同じものを操作中）なら、最初の値のまま
	if (pending_.active && pending_.items.size() == entries.size()) {
		bool same = true;
		for (const Entry* entry : entries) {
			same = same && pending_.Contains(entry->id);
		}
		if (same) {
			return;
		}
	}
	std::vector<JsonValue> before;
	for (const Entry* entry : entries) {
		before.push_back(Snapshot(*entry));
	}
	const std::string label = entries.size() == 1 ? entries.back()->name + " の" + action
		: std::to_string(entries.size()) + " 個の" + action;
	BeginEdit(entries, std::move(before), label);
}

void Outliner::UpdatePendingEdit(bool stillEditing) {
	if (pending_.active && !stillEditing) {
		CommitPendingEdit();
	}
}

void Outliner::CommitPendingEdit() {
	if (!pending_.active) {
		return;
	}
	PendingEdit pending = std::move(pending_);
	pending_ = PendingEdit{};
	UndoStep step;
	step.label = std::move(pending.label);
	for (PendingItem& pendingItem : pending.items) {
		const Entry* entry = FindEntry(pendingItem.entryId);
		if (entry == nullptr) {
			continue;
		}
		StepItem item = MakeItem(*entry);
		item.before = std::move(pendingItem.before);
		item.after = Snapshot(*entry);
		item.overriddenBefore = pendingItem.overriddenBefore;
		item.overriddenAfter = entry->overridden;
		// 値が変わっていなければ（つかんだだけ・同じ値に戻した）、記録しない
		if (item.overriddenBefore == item.overriddenAfter && WriteJson(item.before, 0) == WriteJson(item.after, 0)) {
			continue;
		}
		step.items.push_back(std::move(item));
	}
	if (!step.items.empty()) {
		PushUndoStep(std::move(step));
	}
}

void Outliner::PushUndoStep(UndoStep step) {
	undoSteps_.push_back(std::move(step));
	if (undoSteps_.size() > kMaxUndoSteps) {
		undoSteps_.erase(undoSteps_.begin());
	}
	redoSteps_.clear(); // 新しい操作をしたら、やり直しはできなくなる
}

void Outliner::ApplyState(Entry& entry, const JsonValue& values, bool overridden) {
	entry.target->LoadOverride(values);
	if (entry.onEdited) {
		entry.onEdited(); // 上書きを使わないもの: 変更があったことだけ伝える
		return;
	}
	if (overridden) {
		StoreEntry(entry);
		return;
	}
	// 上書きのない状態に戻す（ファイルの中身からも外す）
	SceneOverrides& overrides = GetSceneOverrides(entry.scene);
	if (overrides.objects.Find(entry.key) != nullptr) {
		overrides.objects = WithoutKey(overrides.objects, entry.key);
		overrides.dirty = true;
	}
	entry.overridden = false;
}

void Outliner::Undo() {
	CommitPendingEdit();
	if (undoSteps_.empty()) {
		return;
	}
	UndoStep step = std::move(undoSteps_.back());
	undoSteps_.pop_back();
	if (step.undoAction) {
		applyingHistory_ = true;
		step.undoAction();
		applyingHistory_ = false;
	} else {
		// 戻したものを選ぶ（まとめて動かしたものは、まとめて）
		ClearSelection();
		for (const StepItem& item : step.items) {
			if (Entry* entry = FindEntry(item.scene, item.key)) {
				ApplyState(*entry, item.before, item.overriddenBefore);
				SelectId(entry->id, true);
			}
		}
	}
	SetStatus("元に戻しました: " + step.label);
	redoSteps_.push_back(std::move(step));
}

void Outliner::Redo() {
	if (pending_.active || redoSteps_.empty()) {
		return;
	}
	UndoStep step = std::move(redoSteps_.back());
	redoSteps_.pop_back();
	if (step.redoAction) {
		applyingHistory_ = true;
		step.redoAction();
		applyingHistory_ = false;
	} else {
		ClearSelection();
		for (const StepItem& item : step.items) {
			if (Entry* entry = FindEntry(item.scene, item.key)) {
				ApplyState(*entry, item.after, item.overriddenAfter);
				SelectId(entry->id, true);
			}
		}
	}
	SetStatus("やり直しました: " + step.label);
	undoSteps_.push_back(std::move(step));
}

std::string Outliner::GetUndoLabel() const {
	if (pending_.active) {
		return pending_.label;
	}
	return undoSteps_.empty() ? std::string() : undoSteps_.back().label;
}

std::string Outliner::GetRedoLabel() const {
	return redoSteps_.empty() ? std::string() : redoSteps_.back().label;
}

void Outliner::NotifySelectedChanged() {
	for (uint32_t id : selection_) {
		if (Entry* entry = FindEntry(id)) {
			StoreEntry(*entry);
		}
	}
}

bool Outliner::ApplyStored(Entry& entry) {
	if (entry.onEdited) {
		return false; // 上書きを使わないもの
	}
	const SceneOverrides& overrides = GetSceneOverrides(entry.scene);
	const JsonValue* stored = overrides.objects.Find(entry.key);
	if (stored == nullptr || !stored->IsObject()) {
		return false;
	}
	const JsonValue* type = stored->Find("type");
	const JsonValue* values = stored->Find("values");
	if (type == nullptr || type->AsString() != entry.target->GetInspectorTypeName() || values == nullptr || !values->IsObject()) {
		DebugUtil::Log("[Outliner] skipped override of " + entry.key + " (type mismatch)\n");
		return false;
	}
	entry.target->LoadOverride(*values);
	return true;
}

void Outliner::StoreEntry(Entry& entry) {
	if (entry.onEdited) {
		entry.onEdited(); // 上書きを使わないもの: 値の保存は、登録した側が行う
		return;
	}
	JsonValue values = JsonValue::MakeObject();
	entry.target->SaveOverride(values);
	JsonValue item = JsonValue::MakeObject();
	item.Set("type", JsonValue(entry.target->GetInspectorTypeName()));
	item.Set("values", std::move(values));

	SceneOverrides& overrides = GetSceneOverrides(entry.scene);
	overrides.objects.Set(entry.key, std::move(item));
	overrides.dirty = true;
	entry.overridden = true;
}

void Outliner::RevertEntry(Entry& entry) {
	entry.target->LoadOverride(entry.defaults);
	SceneOverrides& overrides = GetSceneOverrides(entry.scene);
	if (overrides.objects.Find(entry.key) != nullptr) {
		overrides.objects = WithoutKey(overrides.objects, entry.key);
		overrides.dirty = true;
	}
	entry.overridden = false;
}

bool Outliner::HasUnsavedChanges() const {
	for (const auto& [name, overrides] : scenes_) {
		if (overrides.dirty) {
			return true;
		}
	}
	return false;
}

bool Outliner::SaveOverrides() {
	bool allSaved = true;
	int savedCount = 0;
	for (auto& [sceneName, overrides] : scenes_) {
		if (!overrides.dirty) {
			continue;
		}
		const std::string path = GetOverrideFilePath(sceneName);
		if (overrides.readOnly) {
			SetStatus("保存できません（ファイルが壊れています）: " + path);
			allSaved = false;
			continue;
		}

		JsonValue root = JsonValue::MakeObject();
		root.Set("version", JsonValue(kFileVersion));
		root.Set("scene", JsonValue(sceneName));
		root.Set("objects", overrides.objects);
		const std::string text = WriteJson(root) + "\n";

		std::error_code ec;
		std::filesystem::create_directories(std::filesystem::path(kDataDirectory), ec);
		std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
		if (file) {
			file.write(text.data(), static_cast<std::streamsize>(text.size()));
		}
		if (!file) {
			SetStatus("保存できませんでした: " + path);
			DebugUtil::Log("[Outliner] failed to write " + path + "\n");
			allSaved = false;
			continue;
		}
		overrides.dirty = false;
		overrides.fileText = text;
		++savedCount;
	}
	if (allSaved) {
		SetStatus(savedCount > 0 ? "上書きを保存しました" : "保存する変更はありません");
	}
	return allSaved;
}

void Outliner::ReloadOverrides() {
	// ファイルの値に置き換えるので、それまでの操作の履歴は使えなくなる
	pending_ = PendingEdit{};
	undoSteps_.clear();
	redoSteps_.clear();
	scenes_.clear();
	ReapplyEntries(nullptr);
	if (!currentScene_.empty()) {
		GetSceneOverrides(currentScene_);
	}
	SetStatus("保存した状態に戻しました");
}

void Outliner::ReapplyEntries(const std::string* sceneName) {
	for (Entry& entry : entries_) {
		if (sceneName != nullptr && entry.scene != *sceneName) {
			continue;
		}
		if (entry.onEdited) {
			continue; // 上書きを使わないもの（エディタで置いた物。値は、置いた物のファイルにある）
		}
		// 編集していたものは、まず登録したときの値に戻してから、ファイルの値を乗せる
		// （ファイルにない項目が、編集したままの値で残らないように。編集していないものは、ゲームが変えた今の値のまま）
		if (entry.overridden) {
			entry.target->LoadOverride(entry.defaults);
		}
		entry.overridden = ApplyStored(entry);
	}
}

void Outliner::OnOverrideFileChanged(const std::string& path) {
	// シーンの名前は、ファイル名から ".json" を除いたもの
	const size_t slash = path.find_last_of("/\\");
	std::string sceneName = slash == std::string::npos ? path : path.substr(slash + 1);
	const std::string extension = ".json";
	if (sceneName.size() <= extension.size() || sceneName.compare(sceneName.size() - extension.size(), extension.size(), extension) != 0) {
		return;
	}
	sceneName.resize(sceneName.size() - extension.size());

	auto found = scenes_.find(sceneName);
	if (found == scenes_.end()) {
		return; // まだ読んでいないシーン: 使うときに、新しい中身を読む
	}
	std::ifstream file(std::filesystem::path(path), std::ios::binary);
	std::stringstream buffer;
	buffer << file.rdbuf();
	if (buffer.str() == found->second.fileText) {
		return; // 自分で保存した内容（または、中身が同じ）
	}
	if (found->second.dirty) {
		DebugUtil::Log("[Outliner] 上書きのファイルが外で変更されましたが、保存していない変更があるため、読み直しません: " + path + "\n");
		SetStatus("上書きのファイルが外で変更されました（保存していない変更があるため、読み直していません）");
		return;
	}

	// 読み直す（それまでの操作の履歴は、使えなくなる）
	pending_ = PendingEdit{};
	undoSteps_.clear();
	redoSteps_.clear();
	scenes_.erase(found);
	GetSceneOverrides(sceneName);
	ReapplyEntries(&sceneName);
	DebugUtil::Log("[Outliner] 上書きのファイルを読み直しました: " + path + "\n");
	SetStatus("上書きのファイルを読み直しました（外で変更されました）");
}

void Outliner::SetStatus([[maybe_unused]] const std::string& message) {
#ifdef USE_IMGUI
	status_ = message;
	statusTime_ = ImGui::GetTime();
#endif
}

#ifdef USE_IMGUI

void Outliner::DrawOutlinerWindow() {
	if (!ImGui::Begin(kOutlinerWindowName)) {
		ImGui::End();
		return;
	}

	ImGui::TextDisabled("シーン:");
	ImGui::SameLine();
	ImGui::TextUnformatted(currentScene_.empty() ? "-" : currentScene_.c_str());
	if (HasUnsavedChanges()) {
		ImGui::SameLine();
		ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "（未保存）");
	}

	// Ctrl+A: すべてを選ぶ（このウィンドウを選んでいて、文字を入力していないとき）
	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput &&
		ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A)) {
		SelectAll(false);
	}

	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputTextWithHint("##filter", "検索", filter_, sizeof(filter_));
	ImGui::Separator();

	// フォルダの並び（最初に登録した順）
	std::vector<const std::string*> folders;
	for (const Entry& entry : entries_) {
		bool found = false;
		for (const std::string* folder : folders) {
			found = found || *folder == entry.folder;
		}
		if (!found) {
			folders.push_back(&entry.folder);
		}
	}

	const std::string filter = filter_;
	auto matches = [&](const Entry& entry) {
		return filter.empty() || entry.name.find(filter) != std::string::npos || entry.folder.find(filter) != std::string::npos;
	};
	// 表示している順（Shift+クリックで、範囲を選ぶため）
	std::vector<uint32_t> visibleOrder;
	for (const std::string* folder : folders) {
		for (const Entry& entry : entries_) {
			if (entry.folder == *folder && matches(entry)) {
				visibleOrder.push_back(entry.id);
			}
		}
	}
	uint32_t clickedId = 0;
	bool clickedCtrl = false;
	bool clickedShift = false;
	auto drawEntry = [&](const Entry& entry) {
		ImGui::PushID(static_cast<int>(entry.id));
		const std::string label = entry.overridden ? entry.name + " *" : entry.name;
		const bool selected = std::find(selection_.begin(), selection_.end(), entry.id) != selection_.end();
		if (ImGui::Selectable(label.c_str(), selected, ImGuiSelectableFlags_AllowDoubleClick)) {
			// 選ぶのは、一覧を描き終えてから（描いている途中に、選んでいるものを変えないように）
			clickedId = entry.id;
			clickedCtrl = ImGui::GetIO().KeyCtrl;
			clickedShift = ImGui::GetIO().KeyShift;
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				focusRequested_ = true; // エディタカメラを、これに寄せる
			}
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s%s", entry.target->GetInspectorTypeName(), entry.overridden ? "（上書きあり）" : "");
		}
		// 右クリック: 複製・消すなど（エディタが中身を作る）。選んでいないものなら、それだけを選ぶ
		if (contextMenuHandler_ && ImGui::BeginPopupContextItem("##context")) {
			if (!selected) {
				SelectId(entry.id, false);
			}
			contextMenuHandler_(entry.target);
			ImGui::EndPopup();
		}
		ImGui::PopID();
	};

	if (ImGui::BeginChild("##list")) {
		for (const std::string* folder : folders) {
			if (folder->empty()) {
				for (const Entry& entry : entries_) {
					if (entry.folder.empty() && matches(entry)) {
						drawEntry(entry);
					}
				}
				continue;
			}
			if (ImGui::TreeNodeEx(folder->c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
				for (const Entry& entry : entries_) {
					if (entry.folder == *folder && matches(entry)) {
						drawEntry(entry);
					}
				}
				ImGui::TreePop();
			}
		}
		if (entries_.empty()) {
			ImGui::TextDisabled("登録されたものはありません");
		}
	}
	ImGui::EndChild();

	// クリックで選ぶ: そのまま = それだけ / Ctrl = 足す・外す / Shift = 前にクリックしたものから、ここまで
	if (clickedId != 0) {
		if (clickedShift && lastClickedId_ != 0) {
			auto from = std::find(visibleOrder.begin(), visibleOrder.end(), lastClickedId_);
			auto to = std::find(visibleOrder.begin(), visibleOrder.end(), clickedId);
			if (from != visibleOrder.end() && to != visibleOrder.end()) {
				if (!clickedCtrl) {
					selection_.clear();
				}
				const int step = from <= to ? 1 : -1;
				for (auto it = from;; it += step) {
					SelectId(*it, true);
					if (it == to) {
						break;
					}
				}
			} else {
				SelectId(clickedId, clickedCtrl);
			}
		} else if (clickedCtrl) {
			if (std::find(selection_.begin(), selection_.end(), clickedId) != selection_.end()) {
				Deselect(clickedId);
			} else {
				SelectId(clickedId, true);
			}
			lastClickedId_ = clickedId;
		} else {
			SelectId(clickedId, false);
			lastClickedId_ = clickedId;
		}
	}

	ImGui::End();
}

void Outliner::DrawDetailsWindow() {
	if (!ImGui::Begin(kDetailsWindowName)) {
		ImGui::End();
		return;
	}

	Entry* entry = FindEntry(selectedId_);
	if (entry == nullptr) {
		ImGui::TextDisabled("アウトライナで選ぶと、ここで編集できます");
	} else {
		if (entry->onEdited && renameHandler_) {
			// エディタで置いた物: 名前を変えられる（Enter か、入力欄から出たときに変える）
			if (renameEntryId_ != entry->id) {
				renameEntryId_ = entry->id;
				snprintf(renameBuffer_, sizeof(renameBuffer_), "%s", entry->name.c_str());
			}
			ImGui::SetNextItemWidth((std::max)(120.0f, ImGui::GetContentRegionAvail().x * 0.6f));
			ImGui::InputText("##name", renameBuffer_, sizeof(renameBuffer_));
			if (ImGui::IsItemDeactivatedAfterEdit()) {
				const std::string newName = renameBuffer_;
				renameEntryId_ = 0; // 変えた結果（同じ名前があって _2 が付いたなど）で、入力欄を作り直す
				renameHandler_(entry->target, newName);
				entry = FindEntry(selectedId_); // 名前を変えると、登録し直すことがある
				if (entry == nullptr) {
					ImGui::End();
					return;
				}
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("名前（Enter で決める。同じ名前があれば、後ろに番号が付く）");
			}
		} else {
			ImGui::TextUnformatted(entry->name.c_str());
		}
		ImGui::SameLine();
		ImGui::TextDisabled("(%s)", entry->target->GetInspectorTypeName());
		ImGui::TextDisabled("保存名: %s / %s", entry->scene.c_str(), entry->key.c_str());
		if (selection_.size() > 1) {
			ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "ほかに %d 個を選んでいます（ギズモ・複製・消すは、まとめて。ここの値は、このものだけ）",
				static_cast<int>(selection_.size() - 1));
		}

		if (entry->onEdited) {
			ImGui::TextDisabled("エディタで置いた物（Ctrl+S で、シーンの配置のファイルに保存。Delete で消す・Ctrl+Z で戻す）");
		} else if (entry->overridden) {
			ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "上書きあり");
			ImGui::SameLine();
			if (ImGui::SmallButton("上書きを外す")) {
				// 元に戻せるよう、外す前と後の値を、1つの操作として記録する
				CommitPendingEdit();
				UndoStep step;
				step.label = entry->name + " の上書きを外す";
				StepItem item = MakeItem(*entry);
				item.before = Snapshot(*entry);
				item.overriddenBefore = true;
				RevertEntry(*entry);
				item.after = Snapshot(*entry);
				item.overriddenAfter = false;
				step.items.push_back(std::move(item));
				PushUndoStep(std::move(step));
			}
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("登録したときの値（コードの値）に戻します。保存すると、ファイルからも消えます");
			}
		} else {
			ImGui::TextDisabled("コードの値のまま");
		}
		ImGui::Separator();

		// 元に戻すために、操作を始める前の値を覚えておく（操作中は、最初の値のまま）
		const bool editingThis = pending_.active && pending_.items.size() == 1 && pending_.Contains(entry->id);
		JsonValue before = editingThis ? JsonValue() : Snapshot(*entry);

		ImGui::PushID(static_cast<int>(entry->id));
		if (entry->target->DrawInspector()) {
			if (!editingThis) {
				std::vector<JsonValue> beforeValues;
				beforeValues.push_back(std::move(before));
				BeginEdit({ entry }, std::move(beforeValues), entry->name + " の変更");
			}
			StoreEntry(*entry); // 変えた値を、上書きとして覚える（保存するまでは、ファイルに書かない）
		}
		ImGui::PopID();
	}

	// 保存などの結果を、しばらく表示する
	constexpr double kStatusSeconds = 4.0;
	if (!status_.empty() && ImGui::GetTime() - statusTime_ < kStatusSeconds) {
		ImGui::Separator();
		ImGui::TextDisabled("%s", status_.c_str());
	}

	ImGui::End();
}

#endif // USE_IMGUI

} // namespace Engine
