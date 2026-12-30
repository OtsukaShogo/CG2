#pragma once
#include <memory>
#include <string>
#include <vector>

#include "PlacedObject.h"
#include "Editor/Outliner.h"
#include "Math/Vector3.h"
#include "Serialization/Json.h"

namespace Engine {

class PlaceableRegistry;

/// <summary>
/// シーンの配置（エディタで置いた物の一覧）。シーンごとに1つ（SceneManager が作り、シーンが持つ）。
/// ・シーンが始まるとき、配置のファイル（Resource/Data/Placement/<シーン名>.json）から物を作り、アウトライナに登録する
/// ・エディタから物を足す・消す・複製する・名前を変える（どれも Ctrl+Z で元に戻せる）。Ctrl+S でファイルに保存する
/// ・描くのは、シーンの Draw の中で DrawPlacedObjects を呼んだところ（3D を描く場所に置く）
/// 物の型は PlaceableRegistry に登録したもの（モデルは "Model"）。登録されていない型の物も、値を消さずに持つ
/// </summary>
class ScenePlacement {
public:
	static constexpr const char* kDataDirectory = "Resource/Data/Placement/";
	static constexpr const char* kOutlinerFolder = "Placed"; //!< アウトライナで入れるフォルダ
	static constexpr const char* kDefaultTypeName = "Model"; //!< 型の名前がないとき（前の版のファイル）

	/// <summary>
	/// 物1つ分のデータ（型・名前・値。コピーと貼り付け・元に戻すで使う）
	/// </summary>
	struct ObjectData {
		std::string typeName;
		std::string name;
		JsonValue values = JsonValue::MakeObject();
	};

	ScenePlacement() = default;
	~ScenePlacement();

	ScenePlacement(const ScenePlacement&) = delete;
	ScenePlacement& operator=(const ScenePlacement&) = delete;

	/// <summary>
	/// 配置のファイルを読み、物を作って、アウトライナに登録する（ファイルがなければ、空）
	/// </summary>
	/// <param name="registry">置ける型の一覧（nullptr なら、すべて登録されていない型として持つ）</param>
	/// <param name="context">物が作られるときに使えるもの（素材の読み込みなど）</param>
	/// <param name="outliner">登録するアウトライナ（nullptr なら、登録しない）</param>
	/// <param name="sceneName">シーンの名前（ファイルの名前）</param>
	/// <param name="unsavedText">
	/// 指定すると、ファイルの代わりに、この内容（ToText で作ったもの）から作り、保存していない状態にする
	/// （保存せずにシーンを出て、また入ったとき（停止ボタンなど）に、置いた物を残すため）
	/// </param>
	void Initialize(const PlaceableRegistry* registry, const PlaceableContext& context, Outliner* outliner,
		const std::string& sceneName, const std::string* unsavedText = nullptr);

	/// <summary>
	/// アウトライナから外し、物を消す（元に戻すの履歴からも、この配置の操作を消す）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 物を足す（アウトライナにも登録する。Ctrl+Z で元に戻せる）
	/// </summary>
	/// <param name="typeName">型の名前（PlaceableRegistry に登録したもの）</param>
	/// <param name="position">置く位置</param>
	/// <param name="name">名前（空なら、型のメニューの名前。同じ名前があれば _2, _3 …）</param>
	PlacedObject* Add(const std::string& typeName, const Vector3& position, const std::string& name = "");

	/// <summary>
	/// モデルを足す（"Resource/..." の .obj。名前はファイルの名前。Ctrl+Z で元に戻せる）
	/// </summary>
	PlacedObject* AddModel(const std::string& modelPath, const Vector3& position);

	/// <summary>
	/// データから、物を足す（貼り付け・複製。位置を offset だけずらす。名前が重なれば _2, _3 …。まとめて1つの操作として元に戻せる）
	/// </summary>
	/// <returns>足した物（data と同じ順）</returns>
	std::vector<PlacedObject*> AddFromData(const std::vector<ObjectData>& data, const Vector3& offset, const std::string& label);

	/// <summary>
	/// 物を複製する（この配置の物だけ。少しずらして置く）
	/// </summary>
	std::vector<PlacedObject*> Duplicate(const std::vector<IInspectable*>& targets);

	/// <summary>
	/// 物のデータを取り出す（コピー。この配置の物だけ）
	/// </summary>
	[[nodiscard]] std::vector<ObjectData> Capture(const std::vector<IInspectable*>& targets) const;

	/// <summary>
	/// 物を消す（この配置の物でなければ、何もしない。Ctrl+Z で元に戻せる）
	/// </summary>
	/// <returns>消した場合は true</returns>
	bool Remove(const IInspectable* target);

	/// <summary>
	/// 物をまとめて消す（この配置の物だけ。まとめて1つの操作として元に戻せる）
	/// </summary>
	/// <returns>消した数</returns>
	size_t RemoveMany(const std::vector<IInspectable*>& targets);

	/// <summary>
	/// 名前を変える（同じ名前があれば _2, _3 …。Ctrl+Z で元に戻せる）
	/// </summary>
	/// <returns>変えた場合は true</returns>
	bool Rename(const IInspectable* target, const std::string& newName);

	/// <summary>
	/// この配置の物か
	/// </summary>
	[[nodiscard]] bool Contains(const IInspectable* target) const;

	/// <summary>
	/// 名前で探す（コードから、置いた物を使うとき。なければ nullptr）
	/// </summary>
	[[nodiscard]] PlacedObject* Find(const std::string& name);

	/// <summary>
	/// 置いた物すべて（並びの順。エディタで足したり消したりすると変わるので、持ち続けない）
	/// </summary>
	[[nodiscard]] std::vector<PlacedObject*> GetObjects() const;

	/// <summary>
	/// すべての物を更新する（PlacedObject::Update）
	/// </summary>
	void Update(float deltaTime);

	/// <summary>
	/// すべての物を描く（Object3dCommon::PreDraw の後）
	/// </summary>
	void Draw();

	/// <summary>
	/// すべての物の、デバッグの線を出す（PlacedObject::DrawDebug。一時停止・停止中も、毎フレーム）
	/// </summary>
	void DrawDebug();

	/// <summary>
	/// 配置のファイルに保存する（変更がなければ、何もしない）
	/// </summary>
	/// <returns>保存できた（または、変更がなかった）場合は true</returns>
	bool Save();

	[[nodiscard]] bool HasUnsavedChanges() const { return dirty_; }
	[[nodiscard]] size_t GetCount() const { return objects_.size(); }
	[[nodiscard]] const std::string& GetSceneName() const { return sceneName_; }

	/// <summary>
	/// 今の配置を、配置のファイルと同じ形の文字列にする
	/// </summary>
	[[nodiscard]] std::string ToText() const;

	[[nodiscard]] static std::string GetFilePath(const std::string& sceneName);

	/// <summary>
	/// 名前の後ろの番号を除く（"axis_3" → "axis"。複製の名前を作るため）
	/// </summary>
	[[nodiscard]] static std::string BaseNameOf(const std::string& name);

private:
	struct Placed {
		std::unique_ptr<PlacedObject> object;
		OutlinerHandle handle;
	};

	// 元に戻すで、作り直すためのデータ（並びの位置も）
	struct Snapshot {
		ObjectData data;
		size_t index = 0;
	};

	// 物を作り、並びの index の位置に入れ、アウトライナに登録する（履歴には記録しない）
	PlacedObject* Create(const std::string& typeName, const std::string& name, size_t index = static_cast<size_t>(-1));
	void LoadText(const std::string& text, const std::string& source);
	[[nodiscard]] std::string MakeUniqueName(const std::string& base) const;
	[[nodiscard]] std::string OutlinerKeyPrefix() const { return std::string(kOutlinerFolder) + "/"; }
	[[nodiscard]] Snapshot TakeSnapshot(size_t index) const;
	[[nodiscard]] size_t IndexOf(const IInspectable* target) const;

	// 元に戻す・やり直しで使う（どちらも履歴に記録しない）
	PlacedObject* Restore(const Snapshot& snapshot);
	void RemoveByName(const std::string& name);
	void RenameInternal(const std::string& from, const std::string& to);
	void SelectNames(const std::vector<std::string>& names);

	// 足した物・消した物を、1つの操作として記録する
	void RecordAdded(std::vector<Snapshot> added, const std::string& label);
	void RecordRemoved(std::vector<Snapshot> removed, const std::string& label);

	const PlaceableRegistry* registry_ = nullptr;
	PlaceableContext context_;
	Outliner* outliner_ = nullptr;
	std::string sceneName_;
	std::vector<Placed> objects_;
	bool dirty_ = false;
};

} // namespace Engine
