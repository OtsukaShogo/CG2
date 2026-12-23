#include "Framework.h"

#include "WinApp.h"
#include "DebugUtil.h"
#include "ImGuiManager.h"
#include "Graphics/SrvManager.h"
#include "3D/ParticleManager.h"
#include "Input/Input.h"
#include "Audio/AudioManager.h"
#include "3D/CameraManager.h"

namespace Engine {

Framework::Framework() = default;
Framework::~Framework() = default;

void Framework::Run() {
	Initialize();

	while (!endRequest_) {
		Update();
		// Update中にRequestEnd()された場合は描画せずに抜ける
		if (endRequest_) {
			break;
		}
		Draw();
	}

	Finalize();
}

void Framework::Initialize() {
	// === WinApp ===
	winApp_ = std::make_unique<WinApp>();
	winApp_->Initialize();

	// === DirectX ===
	dx_ = std::make_unique<DirectXCommon>();
	dx_->Initialize(winApp_->GetHwnd(), WinApp::kClientWidth, WinApp::kClientHeight);

	// === SRV ===（SRVを使うすべての機能より先に初期化する）
	srvMgr_ = std::make_unique<SrvManager>();
	srvMgr_->Initialize(dx_.get());

	// === Texture ===
	textureMgr_ = std::make_unique<TextureManager>();
	textureMgr_->Initialize(dx_.get(), srvMgr_.get());
	assetFactory_.Initialize(dx_.get(), textureMgr_.get());

	// デフォルトテクスチャ（白）を作成する。初期化直後でコマンドリストが開いているのでそのままアップロードできる
	textureMgr_->CreateDefaultTextures();

	// === Input ===
	input_ = std::make_unique<Input>();
	input_->Initialize(winApp_.get());

	// === Shader / PSO ===
	shaderMgr_ = std::make_unique<ShaderManager>();
	shaderMgr_->InitializeDXC();

	psoMgr_ = std::make_unique<PipelineStateManager>();
	ID3D12Device* device = dx_->GetDevice();
	psoMgr_->InitializeRootSignature(device);
	psoMgr_->CreateObject3DPipeline(device, shaderMgr_.get());
	psoMgr_->CreateSpritePipeline(device, shaderMgr_.get());
	psoMgr_->CreateParticlePipeline(device, shaderMgr_.get());
	if (DebugDraw::kEnabled) {
		psoMgr_->CreateDebugLinePipeline(device, shaderMgr_.get());
		debugDraw_.Initialize(psoMgr_.get());
	}

	// === Sprite ===
	spriteCommon_.Initialize(device, dx_->GetFrameContext(), psoMgr_.get(),
		static_cast<float>(WinApp::kClientWidth), static_cast<float>(WinApp::kClientHeight),
		textureMgr_->GetWhiteTexture());
	assetFactory_.SetSpriteCommon(&spriteCommon_);

	// === ImGui ===
	imgui_ = std::make_unique<ImGuiManager>();
	imgui_->Initialize(winApp_.get(), dx_.get(), srvMgr_.get());

	// === Audio ===
	audio_ = std::make_unique<AudioManager>();
	audio_->Initialize();

	// === Camera ===
	cameraMgr_ = std::make_unique<CameraManager>();
	cameraMgr_->Initialize(input_.get());

	// === Object3d ===
	object3dCommon_.Initialize(dx_->GetFrameContext(), psoMgr_.get(), cameraMgr_.get());
	assetFactory_.SetObject3dCommon(&object3dCommon_);

	// === Asset ===
	modelMgr_ = std::make_unique<ModelManager>();
	modelMgr_->Initialize(&assetFactory_);
	assetFactory_.SetModelManager(modelMgr_.get());

	// === Particle ===（Update / Draw はシーンが呼ぶ）
	particleMgr_ = std::make_unique<ParticleManager>();
	particleMgr_->Initialize(dx_.get(), srvMgr_.get(), textureMgr_.get(), modelMgr_.get(), psoMgr_.get(), &object3dCommon_, cameraMgr_.get());

	sceneMgr_.Initialize(this);

	initialized_ = true;

	// === ゲーム側の初期化（シーン登録・最初のシーン指定） ===
	OnInitialize();

	// 最初のシーンを生成する（コマンドリストは初期化直後で開いているのでそのままアップロードできる）
	sceneMgr_.ApplyPendingChange();

	// 初期化中に積まれたアップロード等のコマンドをGPUに送信し完了を待つ
	dx_->FlushCommands();
	textureMgr_->ReleaseUploadBuffers(); // 転送完了後なのでアップロード用バッファを解放できる

	// 最初のフレームの dt が初期化時間を含まないようにする
	lastFrameTime_ = std::chrono::steady_clock::now();
}

void Framework::UpdateDeltaTime() {
	auto now = std::chrono::steady_clock::now();
	float dt = std::chrono::duration<float>(now - lastFrameTime_).count();
	lastFrameTime_ = now;

	deltaTime_ = dt > kMaxDeltaTime ? kMaxDeltaTime : dt;
}

void Framework::Update() {
	// Windowsのメッセージ処理（終了メッセージを受け取ったらループを抜ける）
	if (winApp_->ProcessMessage()) {
		RequestEnd();
		return;
	}

	UpdateDeltaTime();

	// 今フレームが使うスロットのGPU処理（2フレーム前）が終わるまで待つ。以降、CPUが書くリソースを安全に更新できる
	dx_->WaitForFrameSlot();

	// シーン切り替え要求があれば、描画開始前に行う
	// （GPUの完了を待ってから旧シーンのリソースを解放し、新シーンの読み込みもここでGPUへ反映する）
	if (sceneMgr_.HasPendingChange()) {
		dx_->WaitIdle(); // 旧シーンのリソースをGPUが使用中でないことを保証する
		dx_->BeginUpload();
		object3dCommon_.ResetLight(); // 前のシーンのライト設定を引き継がない
		sceneMgr_.ApplyPendingChange();
		dx_->FlushCommands();
		textureMgr_->ReleaseUploadBuffers();

		// 読み込み時間が次フレームのdtに混ざらないようにする
		lastFrameTime_ = std::chrono::steady_clock::now();
	}

	imgui_->Begin();
	// ImGuiが入力を使っている間（入力欄への文字入力・ウィンドウ操作など）は、ゲームへ入力を渡さない
	input_->SetKeyboardBlocked(imgui_->WantCaptureKeyboard());
	input_->SetMouseBlocked(imgui_->WantCaptureMouse());

	input_->Update();
	audio_->Update(); // 再生が終わった音声の後始末

	// カメラ更新（F1でデバッグカメラ切り替え）。ゲーム側のOnUpdateより先に行う
	cameraMgr_->Update();

	OnUpdate();
	sceneMgr_.Update();

	// ImGuiの受付終了（シーンの更新でImGuiのウィンドウを作り終えた後）
	imgui_->End();
}

void Framework::Draw() {
	dx_->BeginFrame();

	// DescriptorHeapのセット
	auto* commandList = dx_->GetCommandList();
	srvMgr_->PreDraw();

	OnDraw(commandList);
	sceneMgr_.Draw(commandList);

	// シーンの描画後に、デバッグ線をまとめて描く（ImGuiの前）
	debugDraw_.Render(commandList, *dx_->GetFrameContext()->constantBuffers, cameraMgr_->GetViewProjection());

	imgui_->Draw();

	dx_->EndFrame();
}

void Framework::Finalize() {
	if (!initialized_) {
		return;
	}

	// 以降で解放するリソースを、GPUが使用中でないようにする（描画を2フレーム先行させているため）
	dx_->WaitIdle();

	imgui_->Finalize();

	// D3D12リソースをデバイス解放より前に明示的に解放する
	// これらが生きていると device の参照カウントが残り LIVE_DEVICE 警告でクラッシュする
	sceneMgr_.Finalize();
	OnFinalize();

	particleMgr_.reset();     // パーティクルグループ（インスタンシング用リソース・SRV）と既定の板
	spriteCommon_.Finalize(); // スプライト共有の四角形メッシュ
	object3dCommon_.Finalize();
	modelMgr_->Finalize();   // Model（メッシュ・テクスチャ）を解放（TextureManagerより先）
	textureMgr_->Finalize(); // デフォルトテクスチャ・キャッシュを解放
	audio_->Finalize();
	input_->Finalize();
	psoMgr_.reset();       // ID3D12PipelineState + ID3D12RootSignature
	srvMgr_.reset();       // SRV用ディスクリプタヒープ（SRVを使う機能をすべて解放した後）

	dx_->Finalize();
	winApp_->Finalize();

	initialized_ = false;
}

} // namespace Engine
