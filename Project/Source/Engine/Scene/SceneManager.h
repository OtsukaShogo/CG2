#pragma once
#include <d3d12.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Scene.h"

namespace Engine {

class Framework;
class UnsavedPlacements;

/// <summary>
/// シーンの登録・切り替え・更新・描画を管理するクラス（エディタで作るシーンの管理は DataSceneManager が行う）。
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
	/// <param name="unsavedPlacements">保存せずに出たシーンの配置を預けるもの（借りるだけで、所有はしない）</param>
	void Initialize(Framework* framework, UnsavedPlacements* unsavedPlacements);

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
	/// 今のシーンの、置いた物のデバッグの線（骨・当たり判定など）を出す（一時停止している間も、毎フレーム呼ぶ）
	/// </summary>
	void DrawPlacedDebug();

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
	/// シーンの登録を外す（今のシーンには使わない。先に、ほかのシーンへ切り替える）
	/// </summary>
	void Unregister(const std::string& name);

	/// <summary>
	/// 登録したシーンの名前を変える（登録した順の位置は、そのまま）
	/// </summary>
	void RenameRegistration(const std::string& from, const std::string& to);

	/// <summary>
	/// 今のシーンを終えて、新しい名前で作り直すことを要求する。
	/// 新しい名前は、まだ登録されていなくてよい（SetOnSceneFinished の処理の中で、RenameRegistration で付け替える）
	/// </summary>
	void RestartCurrentSceneAs(const std::string& newName);

	/// <summary>
	/// 切り替えの途中（前のシーンを終えた後、次のシーンを作る前）に行う処理を決める
	/// </summary>
	/// <param name="handler">次のシーンの名前を受け取る（書き換えると、切り替え先が変わる）</param>
	void SetOnSceneFinished(std::function<void(std::string& nextSceneName)> handler) { onSceneFinished_ = std::move(handler); }

private:
	Framework* framework_ = nullptr;
	UnsavedPlacements* unsavedPlacements_ = nullptr;
	std::unordered_map<std::string, SceneFactory> factories_;
	std::vector<std::string> sceneNames_; // 登録した順
	std::function<void(std::string&)> onSceneFinished_;

	std::unique_ptr<Scene> currentScene_;
	std::string currentSceneName_;
	std::string nextSceneName_;
};

} // namespace Engine
