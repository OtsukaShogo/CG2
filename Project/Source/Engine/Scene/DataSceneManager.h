#pragma once
#include <string>
#include <vector>

namespace Engine {

class SceneManager;
class UnsavedPlacements;

/// <summary>
/// データだけのシーン（エディタで作ったシーン。PlacementScene）を、作る・名前を変える・消すクラス。
/// 一覧（Resource/Data/SceneList.json）とファイルの操作は DataSceneList、シーンの切り替えは SceneManager が行う。
/// Framework が1つ持ち、エディタが使う
/// </summary>
class DataSceneManager {
public:
	DataSceneManager() = default;
	~DataSceneManager() = default;

	DataSceneManager(const DataSceneManager&) = delete;
	DataSceneManager& operator=(const DataSceneManager&) = delete;

	/// <summary>
	/// 使うものを渡す（どちらも借りるだけで、所有はしない）。シーンの切り替えの途中の処理（SetOnSceneFinished）も登録する
	/// </summary>
	void Initialize(SceneManager* sceneManager, UnsavedPlacements* unsavedPlacements);

	/// <summary>
	/// 一覧を読み、まだ登録されていない名前を、PlacementScene として SceneManager に登録する。
	/// ゲームのシーンを登録した後（OnInitialize の後）に、Framework が呼ぶ
	/// </summary>
	void RegisterScenes();

	/// <summary>
	/// データだけのシーンか
	/// </summary>
	[[nodiscard]] bool IsDataScene(const std::string& name) const;

	/// <summary>
	/// データだけのシーンの名前
	/// </summary>
	[[nodiscard]] const std::vector<std::string>& GetSceneNames() const { return sceneNames_; }

	/// <summary>
	/// 新しく作る（一覧に足して保存し、登録する。中身は空。切り替えはしない）
	/// </summary>
	/// <param name="name">シーンの名前（英数字と _ -。登録済みの名前は使えない）</param>
	/// <param name="error">作れなかったときの理由</param>
	/// <returns>作れた場合は true</returns>
	bool Create(const std::string& name, std::string* error = nullptr);

	/// <summary>
	/// 名前を変える（一覧と、ファイル（置いた物・上書き）の名前も）。
	/// 今のシーンなら、シーンを作り直す（保存していない置いた物は、そのまま残る）
	/// </summary>
	/// <returns>できた（今のシーンなら、次のフレームで行う）場合は true</returns>
	bool Rename(const std::string& from, const std::string& to, std::string* error = nullptr);

	/// <summary>
	/// 消す（一覧から外し、ファイル（置いた物・上書き）も消す。元に戻せない）。
	/// 今のシーンなら、ほかのシーン（登録した順で最初のもの）に切り替えてから消す
	/// </summary>
	/// <returns>できた（今のシーンなら、次のフレームで行う）場合は true</returns>
	bool Delete(const std::string& name, std::string* error = nullptr);

private:
	// 今のシーンの名前を変える・消すときは、シーンを終えてから行う（ApplyPendingEdit）
	struct PendingEdit {
		enum class Kind { kNone, kRename, kDelete };
		Kind kind = Kind::kNone;
		std::string from;
		std::string to;
	};

	/// <summary>
	/// 待っている操作を行う（シーンを終えた後に、SceneManager から呼ばれる）
	/// </summary>
	/// <param name="nextSceneName">次のシーンの名前（名前を変えられなかったときは、元の名前に戻す）</param>
	void ApplyPendingEdit(std::string& nextSceneName);
	bool ApplyRename(const std::string& from, const std::string& to, std::string* error);
	bool ApplyDelete(const std::string& name, std::string* error);

private:
	SceneManager* sceneManager_ = nullptr;
	UnsavedPlacements* unsavedPlacements_ = nullptr;
	std::vector<std::string> sceneNames_; // データだけのシーンの名前
	PendingEdit pendingEdit_;
};

} // namespace Engine
