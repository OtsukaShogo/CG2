#pragma once
#include <d3d12.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "Scene.h"

namespace Engine {

class Framework;

/// <summary>
/// シーンの登録・切り替え・更新・描画を管理するクラス。
/// 切り替えは要求した次のフレームの頭で行われるため、Update中に ChangeScene() を呼んでも安全
/// </summary>
class SceneManager {
public:
	using SceneFactory = std::function<std::unique_ptr<Scene>()>;

	SceneManager() = default;
	~SceneManager();

	//コピー禁止
	SceneManager(const SceneManager&) = delete;
	SceneManager& operator=(const SceneManager&) = delete;

	/// <summary>
	/// 初期化する
	/// </summary>
	/// <param name="framework">シーンへ渡すFramework</param>
	void Initialize(Framework* framework);

	/// <summary>
	/// シーンを名前付きで登録する
	/// </summary>
	/// <param name="name">シーン名</param>
	/// <param name="factory">シーンを生成する関数</param>
	void Register(const std::string& name, SceneFactory factory);

	/// <summary>
	/// シーン型Tを名前付きで登録する（Tはデフォルトコンストラクタで生成される）
	/// </summary>
	template<class T>
	void Register(const std::string& name) {
		Register(name, []() { return std::make_unique<T>(); });
	}

	/// <summary>
	/// 指定した名前のシーンへの切り替えを要求する（実際の切り替えは ApplyPendingChange() で行われる）
	/// 現在と同じ名前を指定すると、シーンの作り直し（リロード）になる
	/// </summary>
	/// <param name="name">登録済みのシーン名</param>
	void ChangeScene(const std::string& name);

	/// <summary>
	/// 切り替え要求があるかを取得する
	/// </summary>
	[[nodiscard]] bool HasPendingChange() const { return !nextSceneName_.empty(); }

	/// <summary>
	/// 次に切り替えるシーンの名前（切り替えの要求がなければ空）
	/// </summary>
	[[nodiscard]] const std::string& GetPendingSceneName() const { return nextSceneName_; }

	/// <summary>
	/// 切り替え要求を実行する（現シーンのFinalize → 新シーンの生成とInitialize）
	/// </summary>
	void ApplyPendingChange();

	/// <summary>
	/// 現在のシーンを更新する
	/// </summary>
	void Update();

	/// <summary>
	/// 今のシーンの ImGui の画面を作る（エディタで一時停止している間も、毎フレーム呼ぶ）
	/// </summary>
	void DrawImGui();

	/// <summary>
	/// 現在のシーンを描画する
	/// </summary>
	/// <param name="commandList">今フレームのコマンドリスト</param>
	void Draw(ID3D12GraphicsCommandList* commandList);

	/// <summary>
	/// 現在のシーンを終了して破棄する
	/// </summary>
	void Finalize();

	/// <summary>
	/// 現在のシーン名を取得する（シーンがない場合は空文字）
	/// </summary>
	[[nodiscard]] const std::string& GetCurrentSceneName() const { return currentSceneName_; }

	/// <summary>
	/// 登録したシーンの名前（登録した順）
	/// </summary>
	[[nodiscard]] const std::vector<std::string>& GetSceneNames() const { return sceneNames_; }

	/// <summary>
	/// その名前のシーンが登録されているか
	/// </summary>
	[[nodiscard]] bool IsRegistered(const std::string& name) const { return factories_.contains(name); }

	/// <summary>
	/// データだけのシーン（エディタで作ったシーン。PlacementScene）か
	/// </summary>
	[[nodiscard]] bool IsDataScene(const std::string& name) const;

	/// <summary>
	/// データだけのシーンの一覧（Resource/Data/SceneList.json）を読み、まだ登録されていない名前を、PlacementScene として登録する。
	/// ゲームのシーンを登録した後（OnInitialize の後）に、Framework が呼ぶ
	/// </summary>
	void RegisterDataScenes();

	/// <summary>
	/// データだけのシーンを新しく作る（一覧に足して保存し、登録する。中身は空。切り替えはしない）
	/// </summary>
	/// <param name="name">シーンの名前（英数字と _ -。登録済みの名前は使えない）</param>
	/// <param name="error">作れなかったときの理由</param>
	/// <returns>作れた場合は true</returns>
	bool CreateDataScene(const std::string& name, std::string* error = nullptr);

	/// <summary>
	/// データだけのシーンの名前を変える（一覧と、ファイル（置いた物・上書き）の名前も）。
	/// 今のシーンなら、シーンを作り直す（保存していない置いた物は、そのまま残る）
	/// </summary>
	/// <returns>できた（今のシーンなら、次のフレームで行う）場合は true</returns>
	bool RenameDataScene(const std::string& from, const std::string& to, std::string* error = nullptr);

	/// <summary>
	/// データだけのシーンを消す（一覧から外し、ファイル（置いた物・上書き）も消す。元に戻せない）。
	/// 今のシーンなら、ほかのシーン（登録した順で最初のもの）に切り替えてから消す
	/// </summary>
	/// <returns>できた（今のシーンなら、次のフレームで行う）場合は true</returns>
	bool DeleteDataScene(const std::string& name, std::string* error = nullptr);

	/// <summary>
	/// 保存していない置いた物を、すべて捨てる（ほかのシーンのものも）。
	/// 今のシーンの分は、次にシーンを作り直したとき（エディタの停止など）に捨て、保存したファイルから作る
	/// </summary>
	void DiscardUnsavedPlacements();

	/// <summary>
	/// 保存していない置いた物を持ったまま出た、ほかのシーンの名前（また入ると、保存していない状態で戻る）
	/// </summary>
	[[nodiscard]] std::vector<std::string> GetOtherUnsavedPlacementScenes() const;

private:
	Framework* framework_ = nullptr;
	std::unordered_map<std::string, SceneFactory> factories_;
	std::vector<std::string> sceneNames_; // 登録した順
	std::vector<std::string> dataScenes_; // データだけのシーンの名前

	// 今のシーンの名前を変える・消すときは、シーンを終えてから行う（ApplyPendingChange の中）
	struct PendingSceneEdit {
		enum class Kind { kNone, kRename, kDelete };
		Kind kind = Kind::kNone;
		std::string from;
		std::string to;
	};
	PendingSceneEdit pendingEdit_;

	bool ApplyRename(const std::string& from, const std::string& to, std::string* error);
	bool ApplyDelete(const std::string& name, std::string* error);
	std::unique_ptr<Scene> currentScene_;
	std::string currentSceneName_;
	std::string nextSceneName_;
	// 保存せずに出たシーンの配置（シーンの名前 → 内容）。また入ったときに、保存していない状態で戻す
	std::unordered_map<std::string, std::string> unsavedPlacements_;
	bool discardPlacementOnFinalize_ = false; // 次に今のシーンを終えるとき、保存していない置いた物を残さない
};

} // namespace Engine
