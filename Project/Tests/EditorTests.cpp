#include "TestFramework.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "Core/FileWatcher.h"
#include "Editor/Inspectable.h"
#include "Editor/Outliner.h"
#include "Editor/AssetCatalog.h"
#include "Editor/ExpressionTimelineEditor.h"
#include "Math/TransformMatrix.h"
#include "Scene/DataSceneList.h"
#include "Scene/PlaceableRegistry.h"
#include "Scene/PlacedCamera.h"
#include "Scene/PlacedObject.h"
#include "Scene/ScenePlacement.h"

using namespace Engine;

// エディタの処理（元に戻す・選ぶ・置いた物・ファイルの見張り）のテスト。画面（ImGui）は使わない

namespace {

// テスト用の置ける型
class TestSpawn : public PlacedObject {
public:
	int count_ = 3;
	float speed_ = 1.0f;
	int changedCount_ = 0;

protected:
	void OnProperties(InspectorFields& fields) override {
		fields.Int("Count", count_, 1, 20);
		fields.Float("Speed", speed_);
	}
	void OnPropertiesChanged() override { ++changedCount_; }
};

// テスト用の、詳細パネルで編集できるもの（コードで登録するもの）
class TestValue : public Inspectable {
public:
	Vector3 position_ = { 0.0f, 0.0f, 0.0f };
	float value_ = 1.0f;

protected:
	void OnInspect(InspectorFields& fields) override {
		fields.Position("Position", position_);
		fields.Float("Value", value_);
	}
};

PlaceableRegistry MakeRegistry() {
	PlaceableRegistry registry;
	registry.Register<TestSpawn>("TestSpawn", "テストの出る位置");
	return registry;
}

// シーンの名前（ファイルがない名前にして、保存した上書き・配置を読まないようにする）
constexpr const char* kScene = "__EditorTestScene";

// テストの間だけ、作業フォルダを一時フォルダに移す（保存したファイルが、リポジトリに残らないように）
class ScopedTempDirectory {
public:
	ScopedTempDirectory() {
		previous_ = std::filesystem::current_path();
		const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
		path_ = std::filesystem::temp_directory_path() / ("CG2EditorTests_" + std::to_string(stamp));
		std::filesystem::create_directories(path_);
		std::filesystem::current_path(path_);
	}
	~ScopedTempDirectory() {
		std::error_code ec;
		std::filesystem::current_path(previous_, ec);
		std::filesystem::remove_all(path_, ec);
	}
	[[nodiscard]] const std::filesystem::path& Path() const { return path_; }

private:
	std::filesystem::path previous_;
	std::filesystem::path path_;
};

} // namespace

// ===== Outliner =====

TEST_CASE(Outliner_UndoRedoGizmoEdit) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	TestValue value;
	OutlinerHandle handle = outliner.Add("Value", &value);
	outliner.SetSelected(&value);

	outliner.BeginSelectedEdit("移動");
	value.position_.x = 5.0f;
	outliner.NotifySelectedChanged();
	outliner.UpdatePendingEdit(false);
	CHECK(outliner.CanUndo());
	CHECK(outliner.GetUndoLabel() == "Value の移動");

	outliner.Undo();
	CHECK_NEAR(value.position_.x, 0.0, 1e-6);
	CHECK(outliner.CanRedo());
	outliner.Redo();
	CHECK_NEAR(value.position_.x, 5.0, 1e-6);
}

TEST_CASE(Outliner_MultiSelectionEditIsOneStep) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	TestValue a;
	TestValue b;
	OutlinerHandle handleA = outliner.Add("A", &a);
	OutlinerHandle handleB = outliner.Add("B", &b);

	outliner.SetSelected(&a);
	outliner.AddToSelection(&b);
	CHECK(outliner.GetSelectionCount() == 2);
	CHECK(outliner.GetSelected() == &b); // 最後に選んだものが、詳細パネルに出るもの
	CHECK(outliner.IsSelected(&a) && outliner.IsSelected(&b));

	outliner.BeginSelectedEdit("移動");
	a.position_.y = 1.0f;
	b.position_.y = 2.0f;
	outliner.NotifySelectedChanged();
	outliner.UpdatePendingEdit(false);
	CHECK(outliner.GetUndoLabel() == "2 個の移動");

	outliner.Undo(); // まとめて戻る
	CHECK_NEAR(a.position_.y, 0.0, 1e-6);
	CHECK_NEAR(b.position_.y, 0.0, 1e-6);
	CHECK(!outliner.CanUndo());
	CHECK(outliner.GetSelectionCount() == 2); // 戻したものが選ばれる

	outliner.ToggleSelected(&a);
	CHECK(outliner.GetSelectionCount() == 1 && !outliner.IsSelected(&a));
	outliner.ClearSelection();
	CHECK(outliner.GetSelected() == nullptr && outliner.GetSelectionCount() == 0);
}

TEST_CASE(Outliner_RemovingEntryDropsItsHistory) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	TestValue value;
	OutlinerHandle handle = outliner.Add("Value", &value);
	outliner.SetSelected(&value);
	outliner.BeginSelectedEdit("移動");
	value.position_.x = 1.0f;
	outliner.NotifySelectedChanged();
	outliner.UpdatePendingEdit(false);
	CHECK(outliner.CanUndo());

	handle.Reset(); // コードから外したものの操作は、戻せない
	CHECK(!outliner.CanUndo());
	CHECK(outliner.GetEntryCount() == 0);
	CHECK(outliner.GetSelected() == nullptr);
}

TEST_CASE(Outliner_ReloadOverridesRestoresSavedValues) {
	ScopedTempDirectory temp;
	std::filesystem::create_directories(Outliner::kDataDirectory);
	{
		// 保存した上書き: Value だけ（Position はない。項目を足す前に保存したファイルなど）
		TestValue probe;
		std::ofstream file(Outliner::GetOverrideFilePath(kScene), std::ios::binary);
		file << std::string(R"({"version":1,"objects":{"Value":{"type":")") + probe.GetInspectorTypeName() + R"(","values":{"Value":7.0}}}})";
	}
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	TestValue value;
	TestValue moving; // 編集していないもの（ゲームが値を変える）
	OutlinerHandle handle = outliner.Add("Value", &value);
	OutlinerHandle movingHandle = outliner.Add("Moving", &moving);
	CHECK_NEAR(value.value_, 7.0, 1e-6); // 保存した上書きが戻る

	// 詳細パネルで、両方の項目を変える
	outliner.SetSelected(&value);
	outliner.BeginSelectedEdit("移動");
	value.position_.x = 5.0f;
	value.value_ = 3.0f;
	outliner.NotifySelectedChanged();
	outliner.UpdatePendingEdit(false);
	CHECK(outliner.HasUnsavedChanges());
	moving.position_.x = 9.0f; // ゲームが動かした

	// 読み直す: 保存した値（Value）と、ファイルにない項目は登録したときの値（Position）に戻る
	outliner.ReloadOverrides();
	CHECK_NEAR(value.value_, 7.0, 1e-6);
	CHECK_NEAR(value.position_.x, 0.0, 1e-6);
	CHECK(!outliner.HasUnsavedChanges());
	CHECK(!outliner.CanUndo());
	CHECK_NEAR(moving.position_.x, 9.0, 1e-6); // 編集していないものは、そのまま
}

TEST_CASE(Outliner_PickByRayAdditive) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
	PlacedObject* left = placement.Add("TestSpawn", { -3.0f, 0.0f, 0.0f });
	PlacedObject* right = placement.Add("TestSpawn", { 3.0f, 0.0f, 0.0f });

	// 上から下へ、それぞれの真上を通る視線
	CHECK(outliner.PickByRay({ -3.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }));
	CHECK(outliner.GetSelected() == left && outliner.GetSelectionCount() == 1);
	CHECK(outliner.PickByRay({ 3.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, true)); // Ctrl+クリック: 足す
	CHECK(outliner.GetSelectionCount() == 2 && outliner.GetSelected() == right);
	CHECK(outliner.PickByRay({ -3.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, true)); // もう一度: 外す
	CHECK(outliner.GetSelectionCount() == 1 && !outliner.IsSelected(left));
	CHECK(!outliner.PickByRay({ 0.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, true)); // 何もない: そのまま
	CHECK(outliner.GetSelectionCount() == 1);
	CHECK(!outliner.PickByRay({ 0.0f, 10.0f, 0.0f }, { 0.0f, -1.0f, 0.0f })); // 何もない（Ctrl なし）: 外す
	CHECK(outliner.GetSelectionCount() == 0);
}

TEST_CASE(Outliner_SelectWhereAndSelectAll) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
	PlacedObject* left = placement.Add("TestSpawn", { -3.0f, 0.0f, 0.0f });
	PlacedObject* middle = placement.Add("TestSpawn", { 0.0f, 0.0f, 0.0f });
	PlacedObject* right = placement.Add("TestSpawn", { 3.0f, 0.0f, 0.0f });
	auto centerX = [](const InspectorBounds& bounds) { return Transform((bounds.min + bounds.max) * 0.5f, bounds.world).x; };

	// 範囲選択: 中心が X > -1 のもの（真ん中と右）
	outliner.SelectWhere([&](const InspectorBounds& bounds) { return centerX(bounds) > -1.0f; }, false);
	CHECK(outliner.GetSelectionCount() == 2);
	CHECK(!outliner.IsSelected(left) && outliner.IsSelected(middle) && outliner.IsSelected(right));
	// Ctrl で足す（左）
	outliner.SelectWhere([&](const InspectorBounds& bounds) { return centerX(bounds) < -1.0f; }, true);
	CHECK(outliner.GetSelectionCount() == 3);
	// 何も入っていない範囲（Ctrl なし）: 選択を外す
	outliner.SelectWhere([](const InspectorBounds&) { return false; }, false);
	CHECK(outliner.GetSelectionCount() == 0);

	// すべて選ぶ: 詳細パネルに出していたものは、そのまま
	outliner.SetSelected(middle);
	outliner.SelectAll(true);
	CHECK(outliner.GetSelectionCount() == 3);
	CHECK(outliner.GetSelected() == middle);
}

// ===== ScenePlacement =====

TEST_CASE(Placement_AddRemoveUndoRedo) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);

	PlacedObject* spawn = placement.Add("TestSpawn", { 1.0f, 0.0f, 2.0f });
	CHECK(spawn != nullptr && spawn->GetName() == "テストの出る位置");
	CHECK(dynamic_cast<TestSpawn*>(spawn) != nullptr);
	CHECK(spawn->GetTypeName() == "TestSpawn");
	CHECK(placement.HasUnsavedChanges());
	CHECK(outliner.GetEntryCount() == 1);

	// 動かして、消して、順に戻す
	outliner.SetSelected(spawn);
	outliner.BeginSelectedEdit("移動");
	spawn->GetTransform().translate.x = 5.0f;
	outliner.NotifySelectedChanged();
	outliner.UpdatePendingEdit(false);
	CHECK(placement.Remove(spawn));
	CHECK(placement.GetCount() == 0 && outliner.GetEntryCount() == 0);

	outliner.Undo(); // 消したのを戻す（同じ名前・値で作り直す）
	PlacedObject* restored = placement.Find("テストの出る位置");
	CHECK(restored != nullptr && placement.GetCount() == 1);
	CHECK(restored != nullptr && restored->GetPosition().x == 5.0f);
	CHECK(outliner.GetSelected() == restored);
	outliner.Undo(); // 移動を戻す（作り直した物にも効く）
	CHECK(restored != nullptr && restored->GetPosition().x == 1.0f);
	outliner.Undo(); // 置いたのを戻す
	CHECK(placement.GetCount() == 0);
	CHECK(!outliner.CanUndo());

	outliner.Redo();
	outliner.Redo();
	outliner.Redo();
	CHECK(placement.GetCount() == 0); // 置く → 動かす → 消す、までやり直した
	outliner.Undo();
	CHECK(placement.GetCount() == 1 && placement.Find("テストの出る位置")->GetPosition().x == 5.0f);
}

TEST_CASE(Placement_RemoveManyKeepsOrderOnUndo) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
	PlacedObject* a = placement.Add("TestSpawn", { 0.0f, 0.0f, 0.0f }, "A");
	placement.Add("TestSpawn", { 1.0f, 0.0f, 0.0f }, "B");
	PlacedObject* c = placement.Add("TestSpawn", { 2.0f, 0.0f, 0.0f }, "C");

	CHECK(placement.RemoveMany({ c, a }) == 2);
	CHECK(placement.GetCount() == 1);
	CHECK(outliner.GetUndoLabel() == "2 個を消す");
	outliner.Undo();
	const std::vector<PlacedObject*> objects = placement.GetObjects();
	CHECK(objects.size() == 3);
	if (objects.size() == 3) {
		CHECK(objects[0]->GetName() == "A" && objects[1]->GetName() == "B" && objects[2]->GetName() == "C");
	}
	CHECK(outliner.GetSelectionCount() == 2);
}

TEST_CASE(Placement_DuplicateAndPasteNames) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
	TestSpawn* spawn = dynamic_cast<TestSpawn*>(placement.Add("TestSpawn", { 0.0f, 0.0f, 0.0f }, "Spawn"));
	CHECK(spawn != nullptr);
	if (spawn == nullptr) {
		return;
	}
	spawn->count_ = 7;

	std::vector<PlacedObject*> copies = placement.Duplicate({ spawn });
	CHECK(copies.size() == 1);
	CHECK(copies.size() == 1 && copies[0]->GetName() == "Spawn_2");
	CHECK(copies.size() == 1 && dynamic_cast<TestSpawn*>(copies[0])->count_ == 7); // 値も写る
	CHECK(copies.size() == 1 && copies[0]->GetPosition().x == 1.0f);              // 少しずらす

	// 複製の複製は、"Spawn_2_2" ではなく "Spawn_3"
	copies = placement.Duplicate({ copies[0] });
	CHECK(copies.size() == 1 && copies[0]->GetName() == "Spawn_3");

	// 貼り付け: データから、ずらして足す
	const std::vector<ScenePlacement::ObjectData> data = placement.Capture({ spawn });
	std::vector<PlacedObject*> pasted = placement.AddFromData(data, { 0.0f, 0.0f, 5.0f }, "貼り付け");
	CHECK(pasted.size() == 1 && pasted[0]->GetName() == "Spawn_4" && pasted[0]->GetPosition().z == 5.0f);
	CHECK(placement.GetCount() == 4);
	outliner.Undo();
	CHECK(placement.GetCount() == 3);

	CHECK(ScenePlacement::BaseNameOf("axis_12") == "axis");
	CHECK(ScenePlacement::BaseNameOf("axis_x") == "axis_x");
	CHECK(ScenePlacement::BaseNameOf("_3") == "_3");
}

TEST_CASE(Placement_RenameKeepsHistory) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
	PlacedObject* spawn = placement.Add("TestSpawn", { 0.0f, 0.0f, 0.0f }, "Old");
	placement.Add("TestSpawn", { 0.0f, 0.0f, 0.0f }, "Taken");

	outliner.SetSelected(spawn);
	outliner.BeginSelectedEdit("移動");
	spawn->GetTransform().translate.y = 3.0f;
	outliner.NotifySelectedChanged();
	outliner.UpdatePendingEdit(false);

	CHECK(placement.Rename(spawn, "Taken")); // 同じ名前があるので、番号が付く
	CHECK(spawn->GetName() == "Taken_2");
	CHECK(!placement.Rename(spawn, "Taken_2")); // 同じ名前: 変えない

	outliner.Undo(); // 名前を戻す
	CHECK(spawn->GetName() == "Old");
	outliner.Undo(); // 移動を戻す（名前を変える前の操作も、続けて戻せる）
	CHECK(spawn->GetPosition().y == 0.0f);
	outliner.Redo();
	outliner.Redo();
	CHECK(spawn->GetName() == "Taken_2" && spawn->GetPosition().y == 3.0f);
}

TEST_CASE(Placement_SaveLoadRoundTripWithTypes) {
	ScopedTempDirectory temp;
	PlaceableRegistry registry = MakeRegistry();
	{
		Outliner outliner;
		outliner.SetCurrentScene(kScene);
		ScenePlacement placement;
		placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
		TestSpawn* spawn = dynamic_cast<TestSpawn*>(placement.Add("TestSpawn", { 1.0f, 2.0f, 3.0f }, "Spawn"));
		CHECK(spawn != nullptr);
		if (spawn != nullptr) {
			spawn->count_ = 9;
			spawn->GetTransform().rotate.y = 0.5f;
		}
		CHECK(placement.Save());
		CHECK(!placement.HasUnsavedChanges());
	}
	CHECK(std::filesystem::exists(ScenePlacement::GetFilePath(kScene)));
	{
		Outliner outliner;
		outliner.SetCurrentScene(kScene);
		ScenePlacement placement;
		placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
		CHECK(placement.GetCount() == 1);
		TestSpawn* spawn = dynamic_cast<TestSpawn*>(placement.Find("Spawn"));
		CHECK(spawn != nullptr);
		if (spawn != nullptr) {
			CHECK(spawn->count_ == 9);
			CHECK_NEAR(spawn->GetPosition().z, 3.0, 1e-5);
			CHECK_NEAR(spawn->GetTransform().rotate.y, 0.5, 1e-5);
			CHECK(spawn->changedCount_ > 0); // 読み込みで、変わったことが伝わる
		}
		CHECK(!placement.HasUnsavedChanges());
	}
}

TEST_CASE(Placement_UnknownTypeKeepsValues) {
	ScopedTempDirectory temp;
	// 登録されていない型と、型の名前がない前の版の書き方の物
	const std::string text =
		"{ \"version\": 1, \"scene\": \"S\", \"objects\": ["
		"{ \"name\": \"Ghost\", \"type\": \"Removed\", \"values\": { \"Transform\": { \"Translate\": [1, 2, 3] }, \"Secret\": 42 } },"
		"{ \"name\": \"Old\", \"values\": { \"Transform\": { \"Translate\": [0, 0, 0] } } }"
		"] }";
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene, &text);
	CHECK(placement.GetCount() == 2);
	PlacedObject* ghost = placement.Find("Ghost");
	CHECK(ghost != nullptr && dynamic_cast<UnknownPlacedObject*>(ghost) != nullptr);
	CHECK(ghost != nullptr && ghost->GetTypeName() == "Removed");
	CHECK(ghost != nullptr && ghost->GetPosition().y == 2.0f);
	PlacedObject* old = placement.Find("Old");
	CHECK(old != nullptr && old->GetTypeName() == ScenePlacement::kDefaultTypeName); // 型の名前がなければ、モデル

	// 動かして保存し直しても、知らない値（Secret）は消えない
	if (ghost != nullptr) {
		ghost->GetTransform().translate.x = 7.0f;
	}
	const JsonParseResult parsed = ParseJson(placement.ToText());
	CHECK(parsed.ok);
	const JsonValue* objects = parsed.ok ? parsed.value.Find("objects") : nullptr;
	CHECK(objects != nullptr && objects->IsArray() && objects->Size() == 2);
	if (objects != nullptr && objects->Size() == 2) {
		const JsonValue* values = objects->At(0).Find("values");
		CHECK(objects->At(0).Find("type")->AsString() == "Removed");
		CHECK(values != nullptr && values->Find("Secret") != nullptr && values->Find("Secret")->AsNumber() == 42.0);
		const JsonValue* translate = values != nullptr ? values->Find("Transform")->Find("Translate") : nullptr;
		CHECK(translate != nullptr && translate->At(0).AsNumber() == 7.0);
	}
}

TEST_CASE(Placement_FinalizeForgetsHistory) {
	Outliner outliner;
	outliner.SetCurrentScene(kScene);
	PlaceableRegistry registry = MakeRegistry();
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, &outliner, kScene);
	placement.Add("TestSpawn", { 0.0f, 0.0f, 0.0f });
	CHECK(outliner.CanUndo());
	placement.Finalize(); // シーンを出ると、その配置の操作は戻せない（消えた配置を呼ばないように）
	CHECK(!outliner.CanUndo());
	CHECK(outliner.GetEntryCount() == 0);
}

TEST_CASE(Placement_UpdateCallsEachObject) {
	// 動く物（Update を持つ型）: ScenePlacement::Update で、置いた物がすべて更新される
	class Spinner : public PlacedObject {
	public:
		void Update(float deltaTime) override { GetTransform().rotate.y += deltaTime; }
	};
	PlaceableRegistry registry;
	registry.Register<Spinner>("Spinner");
	registry.Register<PlacedCamera>(PlacedCamera::kTypeName, "カメラ");
	ScenePlacement placement;
	placement.Initialize(&registry, PlaceableContext{}, nullptr, kScene);
	PlacedObject* a = placement.Add("Spinner", { 0.0f, 0.0f, 0.0f });
	PlacedObject* b = placement.Add("Spinner", { 1.0f, 0.0f, 0.0f });
	PlacedObject* camera = placement.Add(PlacedCamera::kTypeName, { 0.0f, 5.0f, -10.0f });
	placement.Update(0.5f);
	placement.Update(0.25f);
	CHECK_NEAR(a->GetTransform().rotate.y, 0.75, 1e-6);
	CHECK_NEAR(b->GetTransform().rotate.y, 0.75, 1e-6);
	CHECK(dynamic_cast<PlacedCamera*>(camera) != nullptr);
	CHECK(camera->GetName() == "カメラ");
	CHECK_NEAR(camera->GetTransform().rotate.y, 0.0, 1e-6); // カメラは動かない
}

// ===== データだけのシーンの一覧 =====

TEST_CASE(DataSceneList_NamesAndRoundTrip) {
	CHECK(DataSceneList::IsValidName("Stage1"));
	CHECK(DataSceneList::IsValidName("boss_room-2"));
	CHECK(!DataSceneList::IsValidName(""));
	CHECK(!DataSceneList::IsValidName("a b"));
	CHECK(!DataSceneList::IsValidName("../evil"));
	CHECK(!DataSceneList::IsValidName("ステージ"));
	CHECK(!DataSceneList::IsValidName(std::string(65, 'a')));

	ScopedTempDirectory temp;
	CHECK(DataSceneList::Load().empty()); // ファイルがない: 空
	CHECK(DataSceneList::Save({ "Stage1", "Stage2" }));
	const std::vector<std::string> names = DataSceneList::Load();
	CHECK(names.size() == 2);
	CHECK(names.size() == 2 && names[0] == "Stage1" && names[1] == "Stage2");

	// 手で書き換えて、使えない名前が混ざっても、読み飛ばす
	{ std::ofstream(DataSceneList::kFilePath) << "{ \"scenes\": [\"Ok\", \"bad name\", 3] }"; }
	const std::vector<std::string> filtered = DataSceneList::Load();
	CHECK(filtered.size() == 1 && filtered[0] == "Ok");
}

TEST_CASE(DataSceneList_RenameAndRemoveMoveFiles) {
	ScopedTempDirectory temp;
	CHECK(DataSceneList::Save({ "Stage1", "Stage2" }));
	// Stage1 の置いた物のファイルを作っておく
	std::filesystem::create_directories(ScenePlacement::kDataDirectory);
	{ std::ofstream(ScenePlacement::GetFilePath("Stage1")) << "{ \"objects\": [] }"; }

	std::string error;
	CHECK(!DataSceneList::Rename("Stage1", "Stage2", &error)); // 同じ名前がある
	CHECK(!error.empty());
	CHECK(!DataSceneList::Rename("Stage1", "bad name", &error));
	CHECK(!DataSceneList::Rename("Nothing", "Stage9", &error));

	CHECK(DataSceneList::Rename("Stage1", "Forest", &error));
	std::vector<std::string> names = DataSceneList::Load();
	CHECK(names.size() == 2 && names[0] == "Forest" && names[1] == "Stage2"); // 並びの位置はそのまま
	CHECK(!std::filesystem::exists(ScenePlacement::GetFilePath("Stage1")));
	CHECK(std::filesystem::exists(ScenePlacement::GetFilePath("Forest")));

	// 新しい名前のファイルが残っていたら、何も変えない（上書きして消さない）
	{ std::ofstream(ScenePlacement::GetFilePath("Cave")) << "{}"; }
	CHECK(!DataSceneList::Rename("Forest", "Cave", &error));
	CHECK(std::filesystem::exists(ScenePlacement::GetFilePath("Forest")));
	CHECK(DataSceneList::Load()[0] == "Forest");

	CHECK(DataSceneList::Remove("Forest", &error));
	names = DataSceneList::Load();
	CHECK(names.size() == 1 && names[0] == "Stage2");
	CHECK(!std::filesystem::exists(ScenePlacement::GetFilePath("Forest")));
	CHECK(!DataSceneList::Remove("Forest", &error)); // もうない
}

// ===== FileWatcher =====

TEST_CASE(FileWatcher_DetectsChangedFileOnce) {
	ScopedTempDirectory temp;
	std::filesystem::create_directories("watch/sub");
	{ std::ofstream("watch/a.hlsl") << "a"; }
	{ std::ofstream("watch/sub/b.hlsli") << "b"; }
	{ std::ofstream("watch/c.txt") << "c"; }

	FileWatcher watcher;
	std::vector<std::string> changed;
	watcher.WatchDirectory("watch", { ".hlsl", ".hlsli" }, [&](const std::string& path) { changed.push_back(path); });
	for (int i = 0; i < 4; ++i) {
		watcher.Update(0.6f);
	}
	CHECK(changed.empty()); // 最初からあるファイルは、変わったことにしない

	// 書き換えた（時刻を進める）: 落ち着いてから、1回だけ伝える。見ていない拡張子は伝えない
	const auto bump = [](const char* path) {
		std::filesystem::last_write_time(path, std::filesystem::last_write_time(path) + std::chrono::seconds(5));
	};
	{ std::ofstream("watch/a.hlsl") << "aa"; }
	bump("watch/a.hlsl");
	{ std::ofstream("watch/c.txt") << "cc"; }
	bump("watch/c.txt");
	for (int i = 0; i < 4; ++i) {
		watcher.Update(0.6f);
	}
	CHECK(changed.size() == 1);
	CHECK(changed.size() == 1 && changed[0].find("a.hlsl") != std::string::npos);

	// 下のフォルダのファイルも見る
	{ std::ofstream("watch/sub/b.hlsli") << "bb"; }
	bump("watch/sub/b.hlsli");
	for (int i = 0; i < 4; ++i) {
		watcher.Update(0.6f);
	}
	CHECK(changed.size() == 2);

	// 止めている間は、伝えない
	watcher.SetEnabled(false);
	{ std::ofstream("watch/a.hlsl") << "aaa"; }
	bump("watch/a.hlsl");
	for (int i = 0; i < 4; ++i) {
		watcher.Update(0.6f);
	}
	CHECK(changed.size() == 2);
}

// ===== 素材を動かす・表情のタイムライン =====

TEST_CASE(AssetCatalog_MoveWithCompanionsAndReplacePaths) {
	const std::filesystem::path root = std::filesystem::temp_directory_path() / "cg2_move_test";
	std::filesystem::remove_all(root);
	std::filesystem::create_directories(root / "Model");
	std::filesystem::create_directories(root / "Data");
	const std::string base = AssetCatalog::ToPathString(root);
	auto write = [](const std::filesystem::path& path, const std::string& text) {
		std::ofstream file(path, std::ios::binary);
		file << text;
	};
	auto read = [](const std::filesystem::path& path) {
		std::ifstream file(path, std::ios::binary);
		std::ostringstream stream;
		stream << file.rdbuf();
		return stream.str();
	};
	write(root / "Model" / "Sora.vrm", "model");
	write(root / "Model" / "Sora.face.json", "{}");
	write(root / "Model" / "Sora.spring.json", "{}");
	write(root / "Model" / "Sora2.vrm", "other");
	const std::string from = base + "/Model/Sora.vrm";
	const std::string to = base + "/Characters/Hero.vrm";
	// シーンの配置（同じパス・"#" の付いたアニメーションの名前・似た別のパス）
	write(root / "Data" / "scene.json", "{\"model\":\"" + from + "\",\"key\":\"" + from + "#Wave\",\"other\":\"" + base + "/Model/Sora.vrm.bak\"}");

	CHECK(AssetCatalog::CompanionFilesOf(from).size() == 2);
	std::vector<std::pair<std::string, std::string>> moved;
	std::string error;
	CHECK(AssetCatalog::MoveWithCompanions(from, to, moved, error));
	CHECK(moved.size() == 3);
	CHECK(std::filesystem::exists(root / "Characters" / "Hero.vrm"));
	CHECK(std::filesystem::exists(root / "Characters" / "Hero.face.json"));
	CHECK(std::filesystem::exists(root / "Characters" / "Hero.spring.json"));
	CHECK(!std::filesystem::exists(root / "Model" / "Sora.face.json"));
	CHECK(std::filesystem::exists(root / "Model" / "Sora2.vrm")); // 名前が似ているだけのものは、そのまま

	CHECK(AssetCatalog::ReplacePathInJsonFiles(base, from, to) == 1);
	const std::string scene = read(root / "Data" / "scene.json");
	CHECK(scene.find("\"" + to + "\"") != std::string::npos);
	CHECK(scene.find("\"" + to + "#Wave\"") != std::string::npos);
	CHECK(scene.find(base + "/Model/Sora.vrm.bak") != std::string::npos); // 一部が同じだけのパスは、書き換えない

	// 動かした先に同じ名前があれば、動かさない
	write(root / "Model" / "Sora2.face.json", "{}");
	moved.clear();
	CHECK(!AssetCatalog::MoveWithCompanions(base + "/Model/Sora2.vrm", to, moved, error));
	CHECK(!error.empty());
	CHECK(std::filesystem::exists(root / "Model" / "Sora2.face.json"));
	std::filesystem::remove_all(root);
}

TEST_CASE(ExpressionTimelineEditor_SaveUndoAndCopy) {
	const std::filesystem::path root = std::filesystem::temp_directory_path() / "cg2_face_editor_test";
	std::filesystem::remove_all(root);
	std::filesystem::create_directories(root);
	const std::string modelA = AssetCatalog::ToPathString(root / "A.vrm");
	const std::string modelB = AssetCatalog::ToPathString(root / "B.vrm");

	// B に表情を付けて保存しておく
	ExpressionTimeline timelineB;
	timelineB.animations["#Wave"].GetOrAddTrack("happy").keys.push_back({ 0.5f, 1.0f });
	timelineB.animations["#Idle"].GetOrAddTrack("sad").keys.push_back({ 0.0f, 0.5f });
	std::string error;
	CHECK(SaveExpressionTimeline(ExpressionTimelinePathFor(modelB), timelineB, error));

	ExpressionTimelineEditor editor;
	editor.Open(modelA);
	CHECK(editor.GetModelPath() == modelA);
	CHECK(!editor.HasUnsavedChanges());
	// B から、1 つのアニメーションだけ写す → 変更あり → Undo で戻る
	CHECK(editor.CopyFrom(ExpressionTimelinePathFor(modelB), "#Wave"));
	CHECK(editor.GetTimeline().Find("#Wave") != nullptr);
	CHECK(editor.GetTimeline().Find("#Idle") == nullptr);
	CHECK(editor.HasUnsavedChanges());
	editor.Undo();
	CHECK(editor.GetTimeline().Find("#Wave") == nullptr);
	CHECK(!editor.HasUnsavedChanges());
	editor.Redo();
	CHECK(editor.GetTimeline().Find("#Wave") != nullptr);
	// すべて写す
	CHECK(editor.CopyFrom(ExpressionTimelinePathFor(modelB), ""));
	CHECK(editor.GetTimeline().Find("#Idle") != nullptr);
	// 編集中は、保存する前から、モデルの表情に出る
	editor.ApplyEditing();
	CHECK(GetExpressionTimeline(modelA).Find("#Idle") != nullptr);
	CHECK(editor.Save());
	CHECK(!editor.HasUnsavedChanges());
	CHECK(std::filesystem::exists(ExpressionTimelinePathFor(modelA)));
	// リセット: 最後に保存した状態に戻す
	editor.GetTimeline().animations.erase("#Idle");
	CHECK(editor.HasUnsavedChanges());
	editor.Reset();
	CHECK(!editor.HasUnsavedChanges());
	CHECK(editor.GetTimeline().Find("#Idle") != nullptr);
	std::filesystem::remove_all(root);
}
