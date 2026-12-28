#pragma once
#include <d3d12.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Editor/Outliner.h"
#include "PlacedObject.h"

namespace Engine {

class Framework;
class SceneManager;
class IInspectable;
class ScenePlacement;

/// <summary>
/// シーン（タイトル・ゲーム・リザルトなど1つの画面単位）の基底クラス。
/// 継承して Update / Draw を実装し、SceneManager に登録して使う
/// </summary>
class Scene {
public:
	Scene();
	virtual ~Scene();

	/// <summary>
	/// シーン開始時に1度だけ呼ばれる。アセット読み込みやオブジェクト生成を行う
	/// （ここで行ったテクスチャ読み込み等は呼び出し後に自動でGPUへ反映される）
	/// </summary>
	virtual void Initialize() {}

	/// <summary>
	/// 毎フレーム呼ばれる更新処理
	/// </summary>
	virtual void Update() = 0;

	/// <summary>
	/// 毎フレーム、Update の後に呼ばれる、ImGui の画面を作る処理（調整・確認用のウィンドウ）。
	/// エディタで一時停止している間も呼ばれる（Update は呼ばれない）ので、ゲームを進める処理は書かず、Update に書く
	/// </summary>
	virtual void DrawImGui() {}

	/// <summary>
	/// 毎フレーム呼ばれる描画処理
	/// </summary>
	/// <param name="commandList">今フレームのコマンドリスト</param>
	virtual void Draw(ID3D12GraphicsCommandList* commandList) = 0;

	/// <summary>
	/// シーン終了時に1度だけ呼ばれる。D3D12リソースを保持している場合はここで解放する
	/// </summary>
	virtual void Finalize() {}

protected:
	/// <summary>
	/// エンジンのサブシステムへアクセスするための Framework を取得する
	/// </summary>
	[[nodiscard]] Framework* GetFramework() const { return framework_; }

	/// <summary>
	/// 指定した名前のシーンへ切り替える。切り替えは次フレームの頭で行われる
	/// </summary>
	/// <param name="name">SceneManager に登録済みのシーン名</param>
	void ChangeScene(const std::string& name);

	/// <summary>
	/// エディタのアウトライナに登録する（詳細パネルで編集し、上書きを保存できるようになる）。
	/// 値をコードで決め終えた後（Initialize の最後など）に呼ぶ。保存した上書きがあれば、ここで戻る。
	/// 外すのは自動（シーンの Finalize の直前）。シーンの途中で消すものは RemoveFromEditor で外す
	/// </summary>
	/// <param name="name">表示する名前（コードの変数名など。保存の名前にもなる）</param>
	/// <param name="target">登録するもの（Inspectable / IInspectable を継承したもの）</param>
	/// <param name="folder">アウトライナで入れるフォルダ（空ならフォルダなし）</param>
	void AddToEditor(const std::string& name, IInspectable* target, const std::string& folder = "");

	/// <summary>
	/// AddToEditor で登録したものを、エディタから外す（シーンの途中で、登録したものを消すとき）
	/// </summary>
	void RemoveFromEditor(const IInspectable* target);

	/// <summary>
	/// エディタで置いた物を描く（シーンの Draw の中の、3D を描くところ（Object3dCommon::PreDraw の後）で呼ぶ）。
	/// 置いた物は、シーンが始まるときに、配置のファイル（Resource/Data/Placement/<シーン名>.json）から作られる
	/// </summary>
	void DrawPlacedObjects();

	/// <summary>
	/// エディタで置いた物を更新する（PlacedObject::Update。動く物を置くときに、シーンの Update の中で呼ぶ）
	/// </summary>
	void UpdatePlacedObjects();

	/// <summary>
	/// エディタで置いた物を、名前で探す（コードから使うとき。なければ nullptr。Initialize の中から使える）
	/// </summary>
	[[nodiscard]] PlacedObject* FindPlacedObject(const std::string& name);

	/// <summary>
	/// エディタで置いた物を、名前と型で探す（型が違う・なければ nullptr）: FindPlacedObject&lt;EnemySpawn&gt;("EnemySpawn")
	/// </summary>
	template <class T>
	[[nodiscard]] T* FindPlacedObject(const std::string& name) {
		return dynamic_cast<T*>(FindPlacedObject(name));
	}

	/// <summary>
	/// エディタで置いた物のうち、型が T のものすべて（並びの順）: for (EnemySpawn* spawn : GetPlacedObjects&lt;EnemySpawn&gt;()) { ... }
	/// エディタで足したり消したりすると変わるので、ポインタを持ち続けず、使うときに取り出す
	/// </summary>
	template <class T>
	[[nodiscard]] std::vector<T*> GetPlacedObjects() const {
		std::vector<T*> result;
		for (PlacedObject* object : GetAllPlacedObjects()) {
			if (T* typed = dynamic_cast<T*>(object)) {
				result.push_back(typed);
			}
		}
		return result;
	}

	/// <summary>
	/// エディタで置いた物すべて（並びの順）
	/// </summary>
	[[nodiscard]] std::vector<PlacedObject*> GetAllPlacedObjects() const;

	/// <summary>
	/// このシーンの配置（エディタで置いた物の一覧）
	/// </summary>
	[[nodiscard]] ScenePlacement& GetPlacement();

private:
	friend class SceneManager;

	// AddToEditor で登録したもの（SceneManager が、Finalize の直前に外す）
	std::vector<std::pair<const IInspectable*, OutlinerHandle>> editorEntries_;

	// エディタで置いた物（SceneManager が、Initialize の前に読み込む）
	std::unique_ptr<ScenePlacement> placement_;

	Framework* framework_ = nullptr;
	SceneManager* sceneManager_ = nullptr;
};

} // namespace Engine
