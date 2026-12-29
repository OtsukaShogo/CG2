#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Serialization/Json.h"
#include "Math/Vector3.h"

namespace Engine {

class IInspectable;
class Outliner;
struct InspectorBounds;

/// <summary>
/// Outliner::Add の戻り値。持っている間だけ、アウトライナに並ぶ（破棄・Reset で外れる）。
/// 登録したもの（IInspectable）より先に破棄されるよう、クラスのメンバーにするときは、登録したものより後に書く
/// （または、シーンの Finalize の最初で Reset する）
/// </summary>
class OutlinerHandle {
public:
	OutlinerHandle() = default;
	~OutlinerHandle() { Reset(); }

	OutlinerHandle(const OutlinerHandle&) = delete;
	OutlinerHandle& operator=(const OutlinerHandle&) = delete;
	OutlinerHandle(OutlinerHandle&& other) noexcept;
	OutlinerHandle& operator=(OutlinerHandle&& other) noexcept;

	/// <summary>
	/// アウトライナから外す（何度呼んでもよい）
	/// </summary>
	void Reset();

	[[nodiscard]] bool IsValid() const { return owner_ != nullptr; }

private:
	friend class Outliner;
	OutlinerHandle(Outliner* owner, uint32_t id) : owner_(owner), id_(id) {}

	Outliner* owner_ = nullptr;
	uint32_t id_ = 0;
};

/// <summary>
/// エディタで扱うもの（IInspectable を継承したもの）の一覧。
/// ・コードで作ったものを、シーンが名前を付けて登録する（Add）。オブジェクトの持ち主は、コードのまま
/// ・アウトライナで選び、詳細パネルで編集する。編集した値は「上書き」として、シーンごとの JSON に保存できる
///   （Resource/Data/Scenes/<シーン名>.json）。次に登録したとき（次の起動・シーンの作り直し）に、コードの値の上から戻す
/// ・名前は「フォルダ/名前」で区別する（同じシーンで同じ名前を登録すると、後のものに #2, #3 … が付く）
/// ・詳細パネル・ギズモ・「上書きを外す」での変更は、元に戻す・やり直しができる（Undo / Redo。ドラッグ1回で1つ）
/// 上書きの読み込みは、どのビルドでも行う（画面は USE_IMGUI のときだけ）
/// </summary>
class Outliner {
public:
	static constexpr const char* kOutlinerWindowName = "アウトライナ###Outliner";
	static constexpr const char* kDetailsWindowName = "詳細###Details";
	static constexpr const char* kDataDirectory = "Resource/Data/Scenes/";
	static constexpr const char* kGlobalSceneName = "_Global"; //!< シーンが始まる前に登録したものを入れる名前

	Outliner() = default;
	~Outliner() = default;

	Outliner(const Outliner&) = delete;
	Outliner& operator=(const Outliner&) = delete;

	/// <summary>
	/// 登録する。保存した上書きがあれば、ここで target に戻す（コードで値を決め終えた後に呼ぶ）
	/// </summary>
	/// <param name="name">表示する名前（コードの変数名など）</param>
	/// <param name="target">登録するもの（持ち主はコードのまま。ハンドルより長く生きていること）</param>
	/// <param name="folder">アウトライナで入れるフォルダ（空ならフォルダなし）</param>
	/// <param name="onEdited">
	/// 指定すると、上書きとしては保存せず、編集されたときにこれを呼ぶ（値の保存は、登録した側が行う。エディタで置いた物など）
	/// </param>
	/// <returns>持っている間だけ並ぶハンドル</returns>
	[[nodiscard]] OutlinerHandle Add(const std::string& name, IInspectable* target, const std::string& folder = "", std::function<void()> onEdited = {});

	/// <summary>
	/// これから始まるシーンの名前を伝える（シーンの Initialize より前。Framework が呼ぶ）
	/// </summary>
	void SetCurrentScene(const std::string& sceneName);

	/// <summary>
	/// 変更した上書きを、ファイルに保存する（変更のあったシーンすべて）
	/// </summary>
	/// <returns>すべて保存できた場合は true</returns>
	bool SaveOverrides();

	/// <summary>
	/// 保存していない変更を捨てて、ファイルから読み直し、登録中のものに戻す（ファイルにないものは、登録したときの値に戻す）
	/// </summary>
	void ReloadOverrides();

	/// <summary>
	/// 上書きのファイルが、外で書き換わったことを伝える（ホットリロード。Framework のファイルの見張りが呼ぶ）。
	/// 自分で保存した内容と同じなら、何もしない。保存していない変更があるシーンは、消さないよう、読み直さない
	/// </summary>
	void OnOverrideFileChanged(const std::string& path);

	/// <summary>
	/// 保存していない変更があるか
	/// </summary>
	[[nodiscard]] bool HasUnsavedChanges() const;

	/// <summary>
	/// 選んでいるもの（なければ nullptr）。複数を選んでいるときは、最後に選んだもの（詳細パネルに出すもの）
	/// </summary>
	[[nodiscard]] IInspectable* GetSelected() const;

	/// <summary>
	/// 選んでいるものすべて（選んだ順。最後が GetSelected のもの）
	/// </summary>
	[[nodiscard]] std::vector<IInspectable*> GetSelection() const;

	/// <summary>
	/// 選んでいるか
	/// </summary>
	[[nodiscard]] bool IsSelected(const IInspectable* target) const;

	/// <summary>
	/// 選んでいるものの数
	/// </summary>
	[[nodiscard]] size_t GetSelectionCount() const { return selection_.size(); }

	void ClearSelection();

	/// <summary>
	/// 選んでいるものに足す（すでに選んでいれば、それを詳細パネルに出すものにする）。Ctrl+クリック
	/// </summary>
	void AddToSelection(const IInspectable* target);

	/// <summary>
	/// 選んでいれば外し、選んでいなければ足す
	/// </summary>
	void ToggleSelected(const IInspectable* target);

	/// <summary>
	/// 選ぶものを、まとめて決める（最後のものを、詳細パネルに出す）
	/// </summary>
	void SetSelection(const std::vector<const IInspectable*>& targets);

	/// <summary>
	/// 登録しているものの、表示する名前を変える（保存名も変わる。元に戻すの履歴も、新しい名前に付け替える）。
	/// エディタで置いた物の名前を変えるときに使う（コードで登録したものの名前は、コードで決める）
	/// </summary>
	/// <returns>変えた場合は true</returns>
	bool RenameEntry(const IInspectable* target, const std::string& newName);

	/// <summary>
	/// 詳細パネルで名前を変えられるようにする（エディタで置いた物だけ。変えたら呼ぶ関数を渡す）
	/// </summary>
	void SetRenameHandler(std::function<void(IInspectable*, const std::string&)> handler) { renameHandler_ = std::move(handler); }

	/// <summary>
	/// アウトライナで右クリックしたときのメニューの中身を作る関数を渡す（複製・消すなど）
	/// </summary>
	void SetContextMenuHandler(std::function<void(IInspectable*)> handler) { contextMenuHandler_ = std::move(handler); }

	/// <summary>
	/// 登録しているものの数
	/// </summary>
	[[nodiscard]] size_t GetEntryCount() const { return entries_.size(); }

	/// <summary>
	/// 登録したものだけを選ぶ（登録していなければ、選択を外す）
	/// </summary>
	void SetSelected(const IInspectable* target);

	/// <summary>
	/// 視線（ワールド空間）に当たるもののうち、一番手前のものを選ぶ（枠 GetInspectorBounds を持つものだけ）。
	/// 何にも当たらなければ、選択を外す
	/// </summary>
	/// <param name="origin">視線の始点</param>
	/// <param name="direction">視線の向き</param>
	/// <param name="additive">true なら、当たったものを、選んでいるものに足す・外す（Ctrl+クリック。何にも当たらなければ、そのまま）</param>
	/// <returns>何かに当たった場合は true</returns>
	bool PickByRay(const Vector3& origin, const Vector3& direction, bool additive = false);

	/// <summary>
	/// 枠（GetInspectorBounds）を持つもののうち、inside が true を返すものを選ぶ（ビューポートの範囲選択）。
	/// additive なら、今の選択に足す（false なら、選び直す。当てはまるものがなければ、選択を外す）
	/// </summary>
	void SelectWhere(const std::function<bool(const InspectorBounds&)>& inside, bool additive);

	/// <summary>
	/// すべてを選ぶ（Ctrl+A）。onlyWithBounds なら、枠を持つもの（ビューポートで選べるもの）だけ
	/// </summary>
	void SelectAll(bool onlyWithBounds);

	/// <summary>
	/// 選んでいるもの（複数ならすべて）を、エディタの外（ギズモなど）で変えたことを伝える（上書きとして記録する）
	/// </summary>
	void NotifySelectedChanged();

	/// <summary>
	/// アウトライナでダブルクリックされたか（フォーカスの要求。読むと消える）
	/// </summary>
	[[nodiscard]] bool ConsumeFocusRequest() { return std::exchange(focusRequested_, false); }

	/// <summary>
	/// 選んでいるもの（複数ならすべて）を、これからエディタの外（ギズモなど）で変えることを伝える（元に戻すために、変える前の値を覚える）。
	/// 続けて変える間（ドラッグ中）は、最初の1回の値だけを覚える。まとめて1つの操作として記録する
	/// </summary>
	/// <param name="action">操作の名前（「移動」など。元に戻すメニューに出す）</param>
	void BeginSelectedEdit(const char* action);

	/// <summary>
	/// 毎フレームの最後に呼ぶ。操作が終わったら（ドラッグを離した・入力欄から出た）、1つの操作として記録する
	/// </summary>
	/// <param name="stillEditing">まだ操作中か（ImGui の項目やギズモをつかんでいる）</param>
	void UpdatePendingEdit(bool stillEditing);

	/// <summary>
	/// 最後の操作を元に戻す（その操作をしたものを選ぶ）
	/// </summary>
	void Undo();

	/// <summary>
	/// 元に戻した操作を、やり直す
	/// </summary>
	void Redo();

	[[nodiscard]] bool CanUndo() const { return !undoSteps_.empty() || pending_.active; }
	[[nodiscard]] bool CanRedo() const { return !redoSteps_.empty() && !pending_.active; }

	/// <summary>
	/// 次に元に戻す操作の名前（なければ空）
	/// </summary>
	[[nodiscard]] std::string GetUndoLabel() const;

	/// <summary>
	/// 次にやり直す操作の名前（なければ空）
	/// </summary>
	[[nodiscard]] std::string GetRedoLabel() const;

	/// <summary>
	/// 値の変更ではない操作（物を足す・消すなど）を、元に戻せる操作として記録する（操作をした後に呼ぶ）。
	/// 元に戻す・やり直しの最中（undo / redo の中）に呼ばれたものは、記録しない
	/// </summary>
	/// <param name="label">操作の名前（元に戻すメニューに出す）</param>
	/// <param name="undo">元に戻す処理</param>
	/// <param name="redo">やり直す処理</param>
	/// <param name="owner">記録した側（ForgetHistory で、まとめて消すときの目印）</param>
	void PushAction(const std::string& label, std::function<void()> undo, std::function<void()> redo, const void* owner);

	/// <summary>
	/// 外す（Reset と同じ）。ただし、そのものの操作の履歴を残す（元に戻すで、同じ名前で登録し直すもの。PushAction と一緒に使う）
	/// </summary>
	void ResetKeepingHistory(OutlinerHandle& handle);

	/// <summary>
	/// 履歴から、owner が記録した操作と、scene の keyPrefix で始まる保存名のものの操作を消す（記録した側が消えるときに呼ぶ）
	/// </summary>
	void ForgetHistory(const void* owner, const std::string& scene, const std::string& keyPrefix);

	/// <summary>
	/// 元に戻す・やり直しの最中か
	/// </summary>
	[[nodiscard]] bool IsApplyingHistory() const { return applyingHistory_; }

	/// <summary>
	/// シーンの上書きを保存するファイル
	/// </summary>
	[[nodiscard]] static std::string GetOverrideFilePath(const std::string& sceneName);

#ifdef USE_IMGUI
	/// <summary>
	/// アウトライナのウィンドウ（登録したものの一覧）
	/// </summary>
	void DrawOutlinerWindow();

	/// <summary>
	/// 詳細パネルのウィンドウ（選んだものの編集）
	/// </summary>
	void DrawDetailsWindow();
#endif

private:
	friend class OutlinerHandle;

	struct Entry {
		uint32_t id = 0;
		std::string name;
		std::string folder;
		std::string key;   // 保存するときの名前（"フォルダ/名前"）
		std::string scene; // 登録したときのシーン（保存先）
		IInspectable* target = nullptr;
		JsonValue defaults; // 登録したときの値（上書きを外すときに戻す）
		bool overridden = false;
		std::function<void()> onEdited; // 上書きを使わないもの（値の保存は、登録した側が行う）
	};

	// 1つのものの、変える前と後の値（上書きの有無も戻す）。
	// 対象は、保存名（シーンと "フォルダ/名前"）で探す（消して、元に戻すで登録し直したものにも使えるように）
	struct StepItem {
		std::string scene;
		std::string key;
		JsonValue before;
		JsonValue after;
		bool overriddenBefore = false;
		bool overriddenAfter = false;
	};

	// 元に戻す・やり直しの1つの操作（複数のものを、まとめて動かしたときは、それぞれの値）
	struct UndoStep {
		std::string label;
		std::vector<StepItem> items;
		// 値の変更ではない操作（PushAction）。あれば、こちらを呼ぶ
		std::function<void()> undoAction;
		std::function<void()> redoAction;
		const void* owner = nullptr;
	};

	// 操作中（ドラッグ中など）の、変える前の値
	struct PendingItem {
		uint32_t entryId = 0;
		JsonValue before;
		bool overriddenBefore = false;
	};
	struct PendingEdit {
		bool active = false;
		std::string label;
		std::vector<PendingItem> items;
		[[nodiscard]] bool Contains(uint32_t id) const {
			for (const PendingItem& item : items) {
				if (item.entryId == id) {
					return true;
				}
			}
			return false;
		}
	};

	// シーンごとの上書き（ファイルの中身。登録していないものの分も、そのまま残す）
	struct SceneOverrides {
		JsonValue objects = JsonValue::MakeObject(); // "フォルダ/名前" → { "type": 種類, "values": 値 }
		bool dirty = false;    // 保存していない変更がある
		bool readOnly = false; // ファイルが壊れていて読めなかった（上書きして消さないよう、保存しない）
		std::string fileText;  // 最後に読んだ・保存したファイルの中身（外で書き換わったかを比べる）
	};

	void Remove(uint32_t id, bool keepHistory = false);
	SceneOverrides& GetSceneOverrides(const std::string& sceneName);
	[[nodiscard]] std::string MakeUniqueKey(const std::string& scene, const std::string& baseKey) const;
	[[nodiscard]] Entry* FindEntry(uint32_t id);
	[[nodiscard]] Entry* FindEntry(const std::string& scene, const std::string& key);
	[[nodiscard]] Entry* FindEntry(const IInspectable* target);
	[[nodiscard]] static StepItem MakeItem(const Entry& entry);
	void SelectId(uint32_t id, bool additive); // additive なら足す（すでにあれば、最後に回す）
	void Deselect(uint32_t id);
	void EraseHistoryItems(const std::function<bool(const StepItem&)>& predicate); // 当てはまるものを履歴から除く（空になった操作も）
	bool ApplyStored(Entry& entry);
	void StoreEntry(Entry& entry);
	void RevertEntry(Entry& entry);
	void SetStatus(const std::string& message);
	void ReapplyEntries(const std::string* sceneName); // 保存した上書きを、登録中のものに戻し直す（nullptr なら、すべてのシーン）
	[[nodiscard]] static JsonValue Snapshot(const Entry& entry);
	void BeginEdit(const std::vector<const Entry*>& entries, std::vector<JsonValue> before, const std::string& label);
	void CommitPendingEdit();
	void PushUndoStep(UndoStep step);
	void ApplyState(Entry& entry, const JsonValue& values, bool overridden);

private:
	std::vector<Entry> entries_; // 登録した順
	std::unordered_map<std::string, SceneOverrides> scenes_;
	std::string currentScene_;
	uint32_t nextId_ = 1;
	uint32_t selectedId_ = 0;          // 詳細パネルに出すもの（selection_ の最後）
	std::vector<uint32_t> selection_;  // 選んでいるものすべて（選んだ順）
	uint32_t lastClickedId_ = 0;       // Shift+クリックで、範囲を選ぶときの始まり
	std::function<void(IInspectable*, const std::string&)> renameHandler_;
	std::function<void(IInspectable*)> contextMenuHandler_;
	uint32_t renameEntryId_ = 0; // 名前の入力欄に入れている、ものの番号
	char renameBuffer_[128] = {};
	bool focusRequested_ = false;
	std::string reselectKey_; // 選んでいたものが外れたとき、その保存名（シーンの作り直しで、同じ名前で登録されたら、また選ぶ）

	static constexpr size_t kMaxUndoSteps = 100;
	std::vector<UndoStep> undoSteps_; // 古い順
	std::vector<UndoStep> redoSteps_; // 元に戻した順（最後が、次にやり直すもの）
	PendingEdit pending_;
	bool applyingHistory_ = false; // 元に戻す・やり直しの最中

	char filter_[64] = {};
	std::string status_;      // 保存などの結果（しばらく表示する）
	double statusTime_ = 0.0; // status_ を出した時刻（ImGui の時刻）
};

} // namespace Engine
