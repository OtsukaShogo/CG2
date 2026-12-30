#include "ScenePlacement.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

#include "PlaceableRegistry.h"
#include "Core/DebugUtil.h"

namespace Engine {

namespace {

constexpr int kFileVersion = 2; // 2: 物ごとに型の名前（"type"）を持つ
const Vector3 kDuplicateOffset = { 1.0f, 0.0f, 0.0f }; // 複製した物を、ずらして置く量

// パスから、ファイル名（拡張子なし）を取り出す（"Resource/axis.obj" → "axis"）
std::string StemOf(const std::string& path) {
	const size_t slash = path.find_last_of("/\\");
	std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
	const size_t dot = name.find_last_of('.');
	return dot == std::string::npos ? name : name.substr(0, dot);
}

// 値の "Transform" の "Translate" を、offset だけずらす
void OffsetTranslate(JsonValue& values, const Vector3& offset) {
	const JsonValue* transform = values.Find("Transform");
	const JsonValue* translate = transform != nullptr ? transform->Find("Translate") : nullptr;
	if (translate == nullptr || !translate->IsArray() || translate->Size() < 3) {
		return;
	}
	JsonValue moved = JsonValue::MakeArray();
	const float add[3] = { offset.x, offset.y, offset.z };
	for (size_t i = 0; i < 3; ++i) {
		moved.PushBack(JsonValue(translate->At(i).AsNumber() + static_cast<double>(add[i])));
	}
	JsonValue newTransform = *transform;
	newTransform.Set("Translate", std::move(moved));
	values.Set("Transform", std::move(newTransform));
}

} // namespace

ScenePlacement::~ScenePlacement() {
	Finalize();
}

std::string ScenePlacement::GetFilePath(const std::string& sceneName) {
	return std::string(kDataDirectory) + sceneName + ".json";
}

std::string ScenePlacement::BaseNameOf(const std::string& name) {
	const size_t underscore = name.find_last_of('_');
	if (underscore == std::string::npos || underscore == 0 || underscore + 1 >= name.size()) {
		return name;
	}
	for (size_t i = underscore + 1; i < name.size(); ++i) {
		if (!std::isdigit(static_cast<unsigned char>(name[i]))) {
			return name;
		}
	}
	return name.substr(0, underscore);
}

void ScenePlacement::Initialize(const PlaceableRegistry* registry, const PlaceableContext& context, Outliner* outliner,
	const std::string& sceneName, const std::string* unsavedText) {
	Finalize();
	registry_ = registry;
	context_ = context;
	outliner_ = outliner;
	sceneName_ = sceneName;
	dirty_ = false;

	if (unsavedText != nullptr) {
		LoadText(*unsavedText, "(unsaved)");
		dirty_ = true; // まだファイルに保存していない
		return;
	}
	const std::string path = GetFilePath(sceneName);
	std::ifstream file(std::filesystem::path(path), std::ios::binary);
	if (!file) {
		return; // まだ置いた物がない
	}
	std::stringstream buffer;
	buffer << file.rdbuf();
	LoadText(buffer.str(), path);
}

void ScenePlacement::LoadText(const std::string& text, const std::string& source) {
	const JsonParseResult parsed = ParseJson(text);
	const JsonValue* objects = parsed.ok ? parsed.value.Find("objects") : nullptr;
	if (objects == nullptr || !objects->IsArray()) {
		DebugUtil::Log("[ScenePlacement] cannot read " + source + (parsed.ok ? std::string(": no \"objects\"") : ": " + parsed.error) + "\n");
		return;
	}
	for (size_t i = 0; i < objects->Size(); ++i) {
		const JsonValue& item = objects->At(i);
		const JsonValue* name = item.IsObject() ? item.Find("name") : nullptr;
		const JsonValue* type = item.IsObject() ? item.Find("type") : nullptr;
		const JsonValue* values = item.IsObject() ? item.Find("values") : nullptr;
		if (name == nullptr || !name->IsString() || values == nullptr || !values->IsObject()) {
			continue;
		}
		const std::string typeName = (type != nullptr && type->IsString()) ? type->AsString() : std::string(kDefaultTypeName);
		PlacedObject* placed = Create(typeName, MakeUniqueName(name->AsString()));
		placed->LoadOverride(*values); // モデル・テクスチャも、ここで読み込む
	}
}

void ScenePlacement::Finalize() {
	objects_.clear(); // ハンドルが消えて、アウトライナから外れる（同じ要素の中で、物より先に外れる）
	if (outliner_ != nullptr) {
		// 元に戻す・やり直しの履歴から、この配置の操作を消す（消えたこの配置を、後から呼ばないように）
		outliner_->ForgetHistory(this, sceneName_, OutlinerKeyPrefix());
		outliner_ = nullptr;
	}
	dirty_ = false;
}

std::string ScenePlacement::MakeUniqueName(const std::string& base) const {
	const std::string root = base.empty() ? std::string("Object") : base;
	auto used = [&](const std::string& name) {
		for (const Placed& placed : objects_) {
			if (placed.object->GetName() == name) {
				return true;
			}
		}
		return false;
	};
	if (!used(root)) {
		return root;
	}
	for (int n = 2;; ++n) {
		const std::string name = root + "_" + std::to_string(n);
		if (!used(name)) {
			return name;
		}
	}
}

PlacedObject* ScenePlacement::Create(const std::string& typeName, const std::string& name, size_t index) {
	const PlaceableRegistry::TypeInfo* info = registry_ != nullptr ? registry_->Find(typeName) : nullptr;
	Placed placed;
	if (info != nullptr && info->create) {
		placed.object = info->create();
	}
	if (placed.object == nullptr) {
		DebugUtil::Log("[ScenePlacement] 登録されていない型です（値はそのまま残します）: " + typeName + " (" + name + ")\n");
		placed.object = std::make_unique<UnknownPlacedObject>();
	}
	PlacedObject* object = placed.object.get();
	object->name_ = name;
	object->typeName_ = typeName;
	object->context_ = context_;
	object->OnCreated();
	if (outliner_ != nullptr) {
		// 上書きとしては保存しない（配置のファイルに保存する）。編集されたら、変更ありにする
		placed.handle = outliner_->Add(name, object, kOutlinerFolder, [this]() { dirty_ = true; });
	}
	if (index < objects_.size()) {
		objects_.insert(objects_.begin() + static_cast<std::ptrdiff_t>(index), std::move(placed));
	} else {
		objects_.push_back(std::move(placed));
	}
	return object;
}

size_t ScenePlacement::IndexOf(const IInspectable* target) const {
	for (size_t i = 0; i < objects_.size(); ++i) {
		if (objects_[i].object.get() == target) {
			return i;
		}
	}
	return static_cast<size_t>(-1);
}

ScenePlacement::Snapshot ScenePlacement::TakeSnapshot(size_t index) const {
	Snapshot snapshot;
	const PlacedObject& object = *objects_[index].object;
	snapshot.data.typeName = object.GetTypeName();
	snapshot.data.name = object.GetName();
	object.SaveOverride(snapshot.data.values);
	snapshot.index = index;
	return snapshot;
}

PlacedObject* ScenePlacement::Restore(const Snapshot& snapshot) {
	const std::string name = Find(snapshot.data.name) == nullptr ? snapshot.data.name : MakeUniqueName(snapshot.data.name);
	PlacedObject* object = Create(snapshot.data.typeName, name, snapshot.index);
	object->LoadOverride(snapshot.data.values);
	dirty_ = true;
	return object;
}

void ScenePlacement::RemoveByName(const std::string& name) {
	for (auto it = objects_.begin(); it != objects_.end(); ++it) {
		if (it->object->GetName() == name) {
			if (outliner_ != nullptr) {
				outliner_->ResetKeepingHistory(it->handle); // 元に戻すで作り直すので、操作の履歴は残す
			}
			objects_.erase(it);
			dirty_ = true;
			return;
		}
	}
}

void ScenePlacement::SelectNames(const std::vector<std::string>& names) {
	if (outliner_ == nullptr) {
		return;
	}
	std::vector<const IInspectable*> targets;
	for (const std::string& name : names) {
		if (PlacedObject* object = Find(name)) {
			targets.push_back(object);
		}
	}
	outliner_->SetSelection(targets);
}

void ScenePlacement::RecordAdded(std::vector<Snapshot> added, const std::string& label) {
	if (outliner_ == nullptr || added.empty()) {
		return;
	}
	// 元に戻す: 消す（後ろから） / やり直す: 足したときの値で作り直す（前から）
	outliner_->PushAction(label,
		[this, added]() {
			for (auto it = added.rbegin(); it != added.rend(); ++it) {
				RemoveByName(it->data.name);
			}
		},
		[this, added]() {
			std::vector<std::string> names;
			for (const Snapshot& snapshot : added) {
				names.push_back(Restore(snapshot)->GetName());
			}
			SelectNames(names);
		},
		this);
}

void ScenePlacement::RecordRemoved(std::vector<Snapshot> removed, const std::string& label) {
	if (outliner_ == nullptr || removed.empty()) {
		return;
	}
	// 元に戻す: 作り直す（並びの位置の小さい順に入れると、元の並びに戻る） / やり直す: また消す
	std::sort(removed.begin(), removed.end(), [](const Snapshot& a, const Snapshot& b) { return a.index < b.index; });
	outliner_->PushAction(label,
		[this, removed]() {
			std::vector<std::string> names;
			for (const Snapshot& snapshot : removed) {
				names.push_back(Restore(snapshot)->GetName());
			}
			SelectNames(names);
		},
		[this, removed]() {
			for (const Snapshot& snapshot : removed) {
				RemoveByName(snapshot.data.name);
			}
		},
		this);
}

PlacedObject* ScenePlacement::Add(const std::string& typeName, const Vector3& position, const std::string& name) {
	std::string base = name;
	if (base.empty()) {
		const PlaceableRegistry::TypeInfo* info = registry_ != nullptr ? registry_->Find(typeName) : nullptr;
		base = info != nullptr ? info->displayName : typeName;
	}
	PlacedObject* object = Create(typeName, MakeUniqueName(base));
	object->GetTransform().translate = position;
	object->OnPropertiesChanged();
	dirty_ = true;
	RecordAdded({ TakeSnapshot(IndexOf(object)) }, object->GetName() + " を置く");
	return object;
}

PlacedObject* ScenePlacement::AddModel(const std::string& modelPath, const Vector3& position) {
	PlacedObject* object = Create(kDefaultTypeName, MakeUniqueName(StemOf(modelPath)));
	// モデルのパスは、値として入れる（型を知らなくても、"Model" の項目として読める）
	JsonValue values = JsonValue::MakeObject();
	object->SaveOverride(values);
	values.Set("Model", JsonValue(modelPath));
	object->LoadOverride(values);
	object->GetTransform().translate = position;
	object->OnPropertiesChanged();
	dirty_ = true;
	RecordAdded({ TakeSnapshot(IndexOf(object)) }, object->GetName() + " を置く");
	return object;
}

std::vector<PlacedObject*> ScenePlacement::AddFromData(const std::vector<ObjectData>& data, const Vector3& offset, const std::string& label) {
	std::vector<PlacedObject*> added;
	std::vector<Snapshot> snapshots;
	for (const ObjectData& item : data) {
		JsonValue values = item.values;
		OffsetTranslate(values, offset);
		PlacedObject* object = Create(item.typeName, MakeUniqueName(BaseNameOf(item.name)));
		object->LoadOverride(values);
		added.push_back(object);
	}
	for (PlacedObject* object : added) {
		snapshots.push_back(TakeSnapshot(IndexOf(object)));
	}
	if (!added.empty()) {
		dirty_ = true;
		RecordAdded(std::move(snapshots), label);
	}
	return added;
}

std::vector<ScenePlacement::ObjectData> ScenePlacement::Capture(const std::vector<IInspectable*>& targets) const {
	std::vector<ObjectData> data;
	for (const IInspectable* target : targets) {
		const size_t index = IndexOf(target);
		if (index < objects_.size()) {
			data.push_back(TakeSnapshot(index).data);
		}
	}
	return data;
}

std::vector<PlacedObject*> ScenePlacement::Duplicate(const std::vector<IInspectable*>& targets) {
	const std::vector<ObjectData> data = Capture(targets);
	if (data.empty()) {
		return {};
	}
	const std::string label = data.size() == 1 ? data.front().name + " を複製" : std::to_string(data.size()) + " 個を複製";
	return AddFromData(data, kDuplicateOffset, label);
}

bool ScenePlacement::Remove(const IInspectable* target) {
	return RemoveMany({ const_cast<IInspectable*>(target) }) > 0;
}

size_t ScenePlacement::RemoveMany(const std::vector<IInspectable*>& targets) {
	// 元に戻すために、名前・値・並びの位置を、消す前に覚えておく
	std::vector<Snapshot> removed;
	for (const IInspectable* target : targets) {
		const size_t index = IndexOf(target);
		if (index < objects_.size()) {
			removed.push_back(TakeSnapshot(index));
		}
	}
	for (const Snapshot& snapshot : removed) {
		RemoveByName(snapshot.data.name); // アウトライナから外す（操作の履歴は残す）
	}
	const size_t count = removed.size();
	if (count > 0) {
		const std::string label = count == 1 ? removed.front().data.name + " を消す" : std::to_string(count) + " 個を消す";
		RecordRemoved(std::move(removed), label);
	}
	return count;
}

void ScenePlacement::RenameInternal(const std::string& from, const std::string& to) {
	PlacedObject* object = Find(from);
	if (object == nullptr) {
		return;
	}
	object->name_ = to;
	if (outliner_ != nullptr) {
		outliner_->RenameEntry(object, to);
	}
	dirty_ = true;
}

bool ScenePlacement::Rename(const IInspectable* target, const std::string& newName) {
	const size_t index = IndexOf(target);
	if (index >= objects_.size() || newName.empty() || newName == objects_[index].object->GetName()) {
		return false;
	}
	const std::string from = objects_[index].object->GetName();
	const std::string to = MakeUniqueName(newName);
	RenameInternal(from, to);
	if (outliner_ != nullptr) {
		outliner_->PushAction(from + " の名前を " + to + " に変える",
			[this, from, to]() { RenameInternal(to, from); SelectNames({ from }); },
			[this, from, to]() { RenameInternal(from, to); SelectNames({ to }); },
			this);
	}
	return true;
}

bool ScenePlacement::Contains(const IInspectable* target) const {
	return IndexOf(target) < objects_.size();
}

PlacedObject* ScenePlacement::Find(const std::string& name) {
	for (Placed& placed : objects_) {
		if (placed.object->GetName() == name) {
			return placed.object.get();
		}
	}
	return nullptr;
}

std::vector<PlacedObject*> ScenePlacement::GetObjects() const {
	std::vector<PlacedObject*> result;
	result.reserve(objects_.size());
	for (const Placed& placed : objects_) {
		result.push_back(placed.object.get());
	}
	return result;
}

void ScenePlacement::Update(float deltaTime) {
	// 更新の中で物が足されても大丈夫なよう、数を先に決める
	const size_t count = objects_.size();
	for (size_t i = 0; i < count && i < objects_.size(); ++i) {
		objects_[i].object->Update(deltaTime);
	}
}

void ScenePlacement::Draw() {
	for (Placed& placed : objects_) {
		placed.object->Draw();
	}
}

void ScenePlacement::DrawDebug() {
	for (Placed& placed : objects_) {
		placed.object->DrawDebug();
	}
}

std::string ScenePlacement::ToText() const {
	JsonValue objects = JsonValue::MakeArray();
	for (const Placed& placed : objects_) {
		JsonValue values = JsonValue::MakeObject();
		placed.object->SaveOverride(values);
		JsonValue item = JsonValue::MakeObject();
		item.Set("name", JsonValue(placed.object->GetName()));
		item.Set("type", JsonValue(placed.object->GetTypeName()));
		item.Set("values", std::move(values));
		objects.PushBack(std::move(item));
	}
	JsonValue root = JsonValue::MakeObject();
	root.Set("version", JsonValue(kFileVersion));
	root.Set("scene", JsonValue(sceneName_));
	root.Set("objects", std::move(objects));
	return WriteJson(root) + "\n";
}

bool ScenePlacement::Save() {
	if (!dirty_ || sceneName_.empty()) {
		return true;
	}
	const std::string text = ToText();
	const std::string path = GetFilePath(sceneName_);
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::path(kDataDirectory), ec);
	std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
	if (file) {
		file.write(text.data(), static_cast<std::streamsize>(text.size()));
	}
	if (!file) {
		DebugUtil::Log("[ScenePlacement] failed to write " + path + "\n");
		return false;
	}
	dirty_ = false;
	DebugUtil::Log("[ScenePlacement] 配置を保存しました: " + path + "\n");
	return true;
}

} // namespace Engine
