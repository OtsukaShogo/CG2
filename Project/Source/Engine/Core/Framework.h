#pragma once
#include <d3d12.h>
#include <memory>
#include <chrono>

#include "DirectXCommon.h"
#include "ShaderManager.h"
#include "PipelineStateManager.h"
#include "Asset/AssetFactory.h"
#include "Asset/ModelManager.h"
#include "Scene/SceneManager.h"
#include "DebugTools/DebugDraw.h"
#include "2D/SpriteCommon.h"
#include "3D/Object3dCommon.h"

namespace Engine {

class WinApp;
class Input;
class AudioManager;
class CameraManager;
class SrvManager;
class ParticleManager;
class ImGuiManager;

/// <summary>
/// エンジン全体の初期化・メインループ・終了処理を担う基底クラス。
/// ゲーム側はこのクラスを継承し、OnInitialize / OnUpdate / OnDraw / OnFinalize を実装して Run() を呼ぶ
/// </summary>
class Framework {
public:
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
	/// エンジン初期化後に1度だけ呼ばれる。シーンの登録や最初のシーンの指定、共通アセットの読み込みを行う
	/// （ここで行ったテクスチャ読み込み等は呼び出し後に自動でGPUへ反映される）
	/// </summary>
	virtual void OnInitialize() = 0;

	/// <summary>
	/// 毎フレーム、シーンの更新より先に呼ばれる共通の更新処理。入力・カメラは更新済みで、ImGuiのフレームも開始済み
	/// </summary>
	virtual void OnUpdate() {}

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
	[[nodiscard]] CameraManager* GetCameraManager() const { return cameraMgr_.get(); }
	[[nodiscard]] SceneManager* GetSceneManager() { return &sceneMgr_; }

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
	/// 前回呼び出しからの経過時間を計測して deltaTime_ に反映する
	/// </summary>
	void UpdateDeltaTime();

private:
	// 1フレームの経過時間の上限（デバッグ停止やウィンドウ移動後の大ジャンプ防止）
	static constexpr float kMaxDeltaTime = 0.1f;

	// Framework が持つサブシステム（メンバーは宣言と逆の順に破棄されるので、他が依存するものほど先に宣言する）
	std::unique_ptr<WinApp> winApp_;
	std::unique_ptr<Input> input_;
	std::unique_ptr<AudioManager> audio_;
	std::unique_ptr<CameraManager> cameraMgr_;
	std::unique_ptr<ImGuiManager> imgui_;

	std::unique_ptr<DirectXCommon> dx_;
	std::unique_ptr<SrvManager> srvMgr_; // dx_ より後に宣言する（DirectXCommon より先に破棄されるように）
	std::unique_ptr<TextureManager> textureMgr_;
	std::unique_ptr<ModelManager> modelMgr_;
	std::unique_ptr<ShaderManager> shaderMgr_;
	std::unique_ptr<PipelineStateManager> psoMgr_;
	std::unique_ptr<ParticleManager> particleMgr_;
	DebugDraw debugDraw_;
	SpriteCommon spriteCommon_;
	Object3dCommon object3dCommon_;
	AssetFactory assetFactory_;
	SceneManager sceneMgr_;

	std::chrono::steady_clock::time_point lastFrameTime_;
	float deltaTime_ = 1.0f / 60.0f;
	bool endRequest_ = false;
	bool initialized_ = false;
};

} // namespace Engine
