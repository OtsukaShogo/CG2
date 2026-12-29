#pragma once
#include <d3d12.h>
#include <memory>
#include <chrono>

#include "D3DResourceLeakChecker.h"
#include "DirectXCommon.h"
#include "ShaderManager.h"
#include "PipelineStateManager.h"
#include "FileWatcher.h"
#include "Asset/AssetFactory.h"
#include "Asset/ModelManager.h"
#include "Scene/SceneManager.h"
#include "Scene/DataSceneManager.h"
#include "Scene/UnsavedPlacements.h"
#include "Scene/PlaceableRegistry.h"
#include "DebugTools/DebugDraw.h"
#include "2D/SpriteCommon.h"
#include "3D/Object3dCommon.h"

namespace Engine {

class WinApp;
class Input;
class AudioManager;
class SoundLoader;
class CameraManager;
class SrvManager;
class ParticleManager;
class ImGuiManager;
class EditorManager;

/// <summary>
/// エンジン全体の初期化・メインループ・終了処理を担う基底クラス。
/// ゲーム側はこのクラスを継承し、OnInitialize / OnUpdate / OnDraw / OnFinalize を実装して Run() を呼ぶ
/// </summary>
class Framework {
public:
	/// <summary>
	/// クラッシュダンプの出力とログファイルを準備する（ゲーム側のメンバーが作られるより前）
	/// </summary>
	Framework();
	virtual ~Framework();

	//コピー禁止
	Framework(const Framework&) = delete;
	Framework& operator=(const Framework&) = delete;

	/// <summary>
	/// 初期化→メインループ→終了処理を一括で実行する（終了するまで戻らない）
	/// </summary>
	void Run();

	/// <summary>
	/// ゲームループの終了を要求する（次のフレーム頭でループを抜ける）
	/// </summary>
	void RequestEnd() { endRequest_ = true; }

	/// <summary>
	/// 直前フレームの経過時間（秒）を取得する。極端に大きい値は上限でクランプされる
	/// </summary>
	[[nodiscard]] float GetDeltaTime() const { return deltaTime_; }

protected:
	/// <summary>
	/// ウィンドウのタイトルバーの文字。ゲーム側で決める（Run() の最初に1度だけ呼ばれる）
	/// </summary>
	[[nodiscard]] virtual const wchar_t* GetWindowTitle() const { return L"Game"; }

	/// <summary>
	/// エンジン初期化後に1度だけ呼ばれる。シーンの登録や最初のシーンの指定、共通アセットの読み込みを行う
	/// （ここで行ったテクスチャ読み込み等は呼び出し後に自動でGPUへ反映される）
	/// </summary>
	virtual void OnInitialize() = 0;

	/// <summary>
	/// シーンの切り替えの前（今のシーンの Finalize より前）と、後（新しいシーンの Initialize より後）に呼ばれる。
	/// シーンをまたいで残るもの（BGM など）の後始末に使う
	/// </summary>
	virtual void OnBeforeSceneChange() {}
	virtual void OnAfterSceneChange() {}

	/// <summary>
	/// 毎フレーム、シーンの更新より先に呼ばれる共通の更新処理。入力・カメラは更新済みで、ImGuiのフレームも開始済み
	/// </summary>
	virtual void OnUpdate() {}

	/// <summary>
	/// 毎フレーム、シーンの ImGui の画面より先に呼ばれる、共通の ImGui の画面を作る処理。
	/// エディタで一時停止している間も呼ばれる（OnUpdate は呼ばれない）ので、ゲームを進める処理は OnUpdate に書く
	/// </summary>
	virtual void OnDrawImGui() {}

	/// <summary>
	/// 毎フレーム、シーンの描画より先に呼ばれる共通の描画処理。SRVヒープはセット済みで、ImGuiの描画はシーンの描画後に行われる
	/// </summary>
	/// <param name="commandList">今フレームのコマンドリスト</param>
	virtual void OnDraw(ID3D12GraphicsCommandList* commandList) { (void)commandList; }

	/// <summary>
	/// 終了時に1度だけ呼ばれる（シーンの終了後、デバイス解放より前）。
	/// D3D12リソースを保持している場合はここで解放する
	/// </summary>
	virtual void OnFinalize() {}

public:
	//サブシステムへのアクセサ（シーンからも利用する）
	[[nodiscard]] DirectXCommon* GetDirectX() const { return dx_.get(); }
	[[nodiscard]] SrvManager* GetSrvManager() const { return srvMgr_.get(); }
	[[nodiscard]] PipelineStateManager* GetPipelineStateManager() const { return psoMgr_.get(); }
	[[nodiscard]] AssetFactory* GetAssetFactory() { return &assetFactory_; }
	[[nodiscard]] TextureManager* GetTextureManager() const { return textureMgr_.get(); }
	[[nodiscard]] ModelManager* GetModelManager() const { return modelMgr_.get(); }
	[[nodiscard]] ParticleManager* GetParticleManager() const { return particleMgr_.get(); }
	[[nodiscard]] WinApp* GetWinApp() const { return winApp_.get(); }
	[[nodiscard]] Input* GetInput() const { return input_.get(); }
	[[nodiscard]] AudioManager* GetAudio() const { return audio_.get(); }
	[[nodiscard]] SoundLoader* GetSoundLoader() const { return soundLoader_.get(); }
	[[nodiscard]] CameraManager* GetCameraManager() const { return cameraMgr_.get(); }
	[[nodiscard]] SceneManager* GetSceneManager() { return &sceneMgr_; }
	[[nodiscard]] EditorManager* GetEditor() const { return editor_.get(); }
	[[nodiscard]] PlaceableRegistry& GetPlaceableRegistry() { return placeables_; }

	/// <summary>
	/// エディタで置ける型を登録する（OnInitialize の中で呼ぶ。1行で登録できる）:
	///   RegisterPlaceable&lt;EnemySpawn&gt;("EnemySpawn", "敵の出る位置");
	/// 型の名前は、配置のファイルに保存されるので、後から変えない
	/// </summary>
	/// <typeparam name="T">PlacedObject を継承した型</typeparam>
	/// <param name="typeName">保存する名前</param>
	/// <param name="displayName">エディタの「置く」メニューに出す名前</param>
	template <class T>
	void RegisterPlaceable(const std::string& typeName, const std::string& displayName = "") {
		placeables_.Register<T>(typeName, displayName);
	}

	/// <summary>
	/// ファイルの見張り（ホットリロード）。ゲーム側のファイルも、ここで見張れる（OnInitialize などで WatchFile）。
	/// エンジンは、シェーダー・読み込み済みのテクスチャ・上書きのファイルを見張る（ImGui を使うビルドだけ）
	/// </summary>
	[[nodiscard]] FileWatcher& GetFileWatcher() { return fileWatcher_; }

	/// <summary>
	/// 全スプライトで共有するデータ・処理を取得する。スプライトを描く前に GetSpriteCommon()->PreDraw() を呼ぶ
	/// </summary>
	[[nodiscard]] SpriteCommon* GetSpriteCommon() { return &spriteCommon_; }

	/// <summary>
	/// 全3Dオブジェクトで共有するデータ・処理（ライトを含む）を取得する。3Dオブジェクトを描く前に GetObject3dCommon()->PreDraw() を呼ぶ
	/// </summary>
	[[nodiscard]] Object3dCommon* GetObject3dCommon() { return &object3dCommon_; }

	/// <summary>
	/// デバッグ描画（線・円・箱など）を取得する。Update/Draw中にいつでも呼べ、貯めた線はシーンの描画後に描かれる。Releaseでは何もしない
	/// </summary>
	[[nodiscard]] DebugDraw* GetDebugDraw() { return &debugDraw_; }

private:
	void Initialize();
	void Update();
	void Draw();
	void Finalize();

	/// <summary>
	/// 要求されているシーンの切り替えを行う（エディタの上書き・音の後始末も。コマンドリストが開いているときに呼ぶ）
	/// </summary>
	void ApplySceneChange();

	/// <summary>
	/// ファイルの見張り（ホットリロード）を始める（ImGui を使うビルドだけ）
	/// </summary>
	void SetupHotReload();

	/// <summary>
	/// 前回呼び出しからの経過時間を計測して deltaTime_ に反映する
	/// </summary>
	void UpdateDeltaTime();

private:
	// 1フレームの経過時間の上限（デバッグ停止やウィンドウ移動後の大ジャンプ防止）
	static constexpr float kMaxDeltaTime = 0.1f;

	// エディタの「1コマ送り」で進める時間（秒）
	static constexpr float kStepDeltaTime = 1.0f / 60.0f;

	// リソースのリークの確認（ゲーム側と、下のすべてのメンバーが破棄された後に調べるので、必ず最初に宣言する）
	D3DResourceLeakChecker leakChecker_;

	// Framework が持つサブシステム（メンバーは宣言と逆の順に破棄されるので、他が依存するものほど先に宣言する）
	std::unique_ptr<WinApp> winApp_;
	std::unique_ptr<Input> input_;
	std::unique_ptr<SoundLoader> soundLoader_; // 音声ファイルの読み込みと保持
	std::unique_ptr<AudioManager> audio_;      // 音声の再生
	std::unique_ptr<CameraManager> cameraMgr_;
	std::unique_ptr<ImGuiManager> imgui_;

	std::unique_ptr<DirectXCommon> dx_;
	std::unique_ptr<SrvManager> srvMgr_; // dx_ より後に宣言する（DirectXCommon より先に破棄されるように）
	std::unique_ptr<TextureManager> textureMgr_;
	std::unique_ptr<ModelManager> modelMgr_;
	std::unique_ptr<ShaderManager> shaderMgr_;
	std::unique_ptr<PipelineStateManager> psoMgr_;
	std::unique_ptr<ParticleManager> particleMgr_;
	std::unique_ptr<EditorManager> editor_; // ビューポート用のテクスチャ（SRV）を持つので、srvMgr_ より後に宣言する
	DebugDraw debugDraw_;
	FileWatcher fileWatcher_;
	SpriteCommon spriteCommon_;
	Object3dCommon object3dCommon_;
	AssetFactory assetFactory_;
	PlaceableRegistry placeables_; // エディタで置ける型（シーンの置いた物より後に破棄されるよう、sceneMgr_ より前に宣言する）
	UnsavedPlacements unsavedPlacements_; // 保存せずに出たシーンの配置（下の2つが使うので、先に宣言する）
	SceneManager sceneMgr_;
	DataSceneManager dataSceneMgr_;       // エディタで作るシーンの管理

	std::chrono::steady_clock::time_point lastFrameTime_;
	float deltaTime_ = 1.0f / 60.0f;
	float rawFrameMs_ = 0.0f; // 前のフレームからの、実際の時間（ミリ秒。kMaxDeltaTime で切らない。エディタの統計に出す）
	bool endRequest_ = false;
	bool initialized_ = false;
};

} // namespace Engine
