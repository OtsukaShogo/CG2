#include "Framework.h"

#include "WinApp.h"
#include "DebugUtil.h"
#include "ImGuiManager.h"
#include "Editor/EditorManager.h"
#include "Graphics/SrvManager.h"
#include "3D/ParticleManager.h"
#include "Input/Input.h"
#include "Audio/AudioManager.h"
#include "Audio/SoundLoader.h"
#include "3D/CameraManager.h"
#include "Scene/PlacedModel.h"
#include "Animation/AnimationController.h"
#include "Animation/SpringBoneProfile.h"
#include "Animation/ExpressionTimeline.h"
#include "Scene/PlacedCamera.h"

namespace Engine {

Framework::Framework() {
	SetUnhandledExceptionFilter(DebugUtil::ExportDump);
	DebugUtil::CreateLogFile();
}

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
	winApp_->Initialize(GetWindowTitle());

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
	psoMgr_->SetSampleCount(dx_->GetSampleCount()); // シーンの描画先の MSAA の数と合わせる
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
	soundLoader_ = std::make_unique<SoundLoader>();
	soundLoader_->Initialize();
	audio_ = std::make_unique<AudioManager>();
	audio_->Initialize();

	// === Camera ===
	cameraMgr_ = std::make_unique<CameraManager>();
	cameraMgr_->Initialize(input_.get());

	// === Editor ===（画面は ImGui を使うビルドだけ。Release では、保存した上書きの読み込みだけ行う）
	editor_ = std::make_unique<EditorManager>();
	editor_->Initialize(dx_.get(), srvMgr_.get(), cameraMgr_.get(), input_.get(), &debugDraw_,
		static_cast<uint32_t>(WinApp::kClientWidth), static_cast<uint32_t>(WinApp::kClientHeight));

	// === Object3d ===
	object3dCommon_.Initialize(dx_->GetFrameContext(), psoMgr_.get(), cameraMgr_.get());
	assetFactory_.SetObject3dCommon(&object3dCommon_);
	// 足元の影は、床などの 3D を描いた後に描く（スプライトを描き始める前か、シーンを描き終えたとき）
	spriteCommon_.SetBeforePreDraw([this]() { object3dCommon_.FlushShadows(); });

	// === Asset ===
	modelMgr_ = std::make_unique<ModelManager>();
	modelMgr_->Initialize(&assetFactory_);
	assetFactory_.SetModelManager(modelMgr_.get());
	editor_->InitializeAssets(textureMgr_.get(), audio_.get(), soundLoader_.get()); // コンテンツブラウザ（サムネイル・音の試し聞き）
	editor_->SetWindow(winApp_.get()); // メニューの「全画面」

	// エディタで置ける型（モデルは最初から。ゲームの型は OnInitialize で RegisterPlaceable する）
	RegisterPlaceable<PlacedModel>(PlacedModel::kTypeName, "モデル（箱）");
	RegisterPlaceable<PlacedCamera>(PlacedCamera::kTypeName, "カメラ");
	editor_->SetPlaceableRegistry(&placeables_);
	editor_->SetSceneManagers(&sceneMgr_, &dataSceneMgr_, &unsavedPlacements_);

	// === Particle ===（Update / Draw はシーンが呼ぶ）
	particleMgr_ = std::make_unique<ParticleManager>();
	particleMgr_->Initialize(dx_.get(), srvMgr_.get(), textureMgr_.get(), modelMgr_.get(), psoMgr_.get(), &object3dCommon_, cameraMgr_.get());

	sceneMgr_.Initialize(this, &unsavedPlacements_);
	dataSceneMgr_.Initialize(&sceneMgr_, &unsavedPlacements_);
	SetupHotReload();

	initialized_ = true;

	// === ゲーム側の初期化（シーン登録・最初のシーン指定） ===
	OnInitialize();

	// エディタで作った、データだけのシーン（Resource/Data/SceneList.json）を登録する（ゲームのシーンと同じ名前なら、ゲームのものを使う）
	dataSceneMgr_.RegisterScenes();

	// エディタの設定（前の起動のもの）を戻す。前に開いていたシーンがあれば、そこから始める
	const std::string startScene = editor_->LoadSettings();
	if (!startScene.empty()) {
		sceneMgr_.ChangeScene(startScene);
	}

	// 最初のシーンを生成する（コマンドリストは初期化直後で開いているのでそのままアップロードできる）
	ApplySceneChange();

	// 初期化中に積まれたアップロード等のコマンドをGPUに送信し完了を待つ
	dx_->FlushCommands();
	textureMgr_->ReleaseUploadBuffers(); // 転送完了後なのでアップロード用バッファを解放できる

	// 最初のフレームの dt が初期化時間を含まないようにする
	lastFrameTime_ = std::chrono::steady_clock::now();
}

namespace {

// 処理の時間を測る（エディタの統計に出す）
using StatsClock = std::chrono::steady_clock;
float ElapsedMs(StatsClock::time_point from) {
	return std::chrono::duration<float, std::milli>(StatsClock::now() - from).count();
}

} // namespace

void Framework::SetupHotReload() {
#ifdef USE_IMGUI
	// シェーダー: 直したら、パイプラインを作り直す（コンパイルに失敗したら、前のまま）
	fileWatcher_.WatchDirectory("Resource/Shader", { ".hlsl", ".hlsli" }, [this](const std::string& path) {
		dx_->WaitIdle(); // 古いパイプラインを、GPU が使い終わってから手放す
		if (psoMgr_->ReloadShaders(dx_->GetDevice(), shaderMgr_.get())) {
			DebugUtil::Log("[HotReload] シェーダーを読み直しました: " + path + "\n");
		} else {
			DebugUtil::Log("[HotReload] シェーダーのコンパイルに失敗しました（前のまま）: " + path + "\n");
		}
	});
	// テクスチャ: 読み込み済みのものだけ、読み直す（使っているスプライト・モデルは、そのまま新しい画像になる）
	fileWatcher_.WatchDirectory("Resource", { ".png", ".jpg", ".jpeg", ".bmp", ".dds" }, [this](const std::string& path) {
		if (textureMgr_->IsLoaded(path)) {
			textureMgr_->ReloadTexture(path);
		}
	});
	// 上書きのファイル（エディタで保存したもの）: 外で書き換えたら、読み直す
	fileWatcher_.WatchDirectory(Outliner::kDataDirectory, { ".json" }, [this](const std::string& path) {
		editor_->GetOutliner().OnOverrideFileChanged(path);
	});
	// アニメーションの切り替え（*.controller.json）・揺れものの設定（*.spring.json）・表情のタイムライン（*.face.json）: 外で書き換えたら、使っているモデルと編集のウィンドウが読み直す
	fileWatcher_.WatchDirectory("Resource", { ".json" }, [](const std::string& path) {
		auto endsWith = [&path](std::string_view suffix) {
			return path.size() >= suffix.size() && path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0;
		};
		if (endsWith(".controller.json")) {
			NotifyAnimationControllerChanged(path);
		} else if (endsWith(".spring.json")) {
			NotifySpringBoneProfileChanged(path); // 揺れものの設定（モデルごと）
		} else if (endsWith(".face.json")) {
			NotifyExpressionTimelineChanged(path); // 表情のタイムライン（モデルごと）
		}
	});
#else
	fileWatcher_.SetEnabled(false); // Release では見張らない
#endif
}

void Framework::UpdateDeltaTime() {
	auto now = std::chrono::steady_clock::now();
	float dt = std::chrono::duration<float>(now - lastFrameTime_).count();
	lastFrameTime_ = now;
	rawFrameMs_ = dt * 1000.0f;

	deltaTime_ = dt > kMaxDeltaTime ? kMaxDeltaTime : dt;
}

void Framework::ApplySceneChange() {
	// エディタで止まっているとき（起動した直後・停止・メニューでの切り替え）は、前のシーンの音を残さない。
	// 新しいシーンが Initialize で鳴らした音は、再生するまで待たせる
	audio_->SetPaused(editor_->IsPaused());
	if (editor_->IsPaused()) {
		audio_->StopGameVoices();
	}

	editor_->GetOutliner().SetCurrentScene(sceneMgr_.GetPendingSceneName()); // シーンが登録するものに、保存した上書きを戻せるように
	OnBeforeSceneChange();
	sceneMgr_.ApplyPendingChange();
	OnAfterSceneChange();
}

void Framework::Update() {
	// Windowsのメッセージ処理（終了メッセージを受け取ったらループを抜ける）
	if (winApp_->ProcessMessage()) {
		RequestEnd();
		return;
	}

	// ウィンドウの大きさが変わった（枠のドラッグ・最大化・F11 の全画面）: 画面の大きさを合わせる（描画の合間なので、ここで作り直せる）
	uint32_t clientWidth = 0;
	uint32_t clientHeight = 0;
	if (winApp_->ConsumeResize(clientWidth, clientHeight)) {
		dx_->Resize(clientWidth, clientHeight);
	}

	UpdateDeltaTime();

	StatsWindow& stats = editor_->GetStats();
	StatsClock::time_point sectionStart = StatsClock::now();

	// 今フレームが使うスロットのGPU処理（2フレーム前）が終わるまで待つ。以降、CPUが書くリソースを安全に更新できる
	dx_->WaitForFrameSlot();
	stats.SetSectionTime(StatsWindow::Section::kWaitGpu, ElapsedMs(sectionStart));

	// エディタの「停止」: 今のシーンを作り直す（最初の状態に戻す）
	if (editor_->ConsumeRestartRequest() && !sceneMgr_.HasPendingChange()) {
		sceneMgr_.ChangeScene(sceneMgr_.GetCurrentSceneName());
	}

	// シーン切り替え要求があれば、描画開始前に行う
	// （GPUの完了を待ってから旧シーンのリソースを解放し、新シーンの読み込みもここでGPUへ反映する）
	if (sceneMgr_.HasPendingChange()) {
		sectionStart = StatsClock::now();
		dx_->WaitIdle(); // 旧シーンのリソースをGPUが使用中でないことを保証する
		dx_->BeginUpload();
		object3dCommon_.ResetLight(); // 前のシーンのライト設定を引き継がない
		ApplySceneChange();
		debugDraw_.ClearSavedFrame(); // 一時停止中に出し続ける線は、前のシーンのものなので捨てる
		dx_->FlushCommands();
		textureMgr_->ReleaseUploadBuffers();

		// 読み込み時間が次フレームのdtに混ざらないようにする
		lastFrameTime_ = std::chrono::steady_clock::now();
		stats.SetSectionTime(StatsWindow::Section::kSceneChange, ElapsedMs(sectionStart));
	}

	// ファイルの見張り（ホットリロード）。描画を始める前なので、テクスチャの読み直しなどが、ここでできる
	fileWatcher_.Update(deltaTime_);

	sectionStart = StatsClock::now();
	imgui_->Begin();
	editor_->BeginFrame(); // エディタのメニューバーと、画面全体のドッキング（ほかのウィンドウより先に作る）

	// ImGuiが入力を使っている間（入力欄への文字入力・ウィンドウ操作など）は、ゲームへ入力を渡さない。
	// ただし、エディタのビューポートの上では、マウスをゲームとエディタカメラに渡す
	input_->SetKeyboardBlocked(imgui_->WantCaptureKeyboard());
	input_->SetMouseBlocked(imgui_->WantCaptureMouse() && !editor_->IsViewportActive());
	stats.SetSectionTime(StatsWindow::Section::kImGui, ElapsedMs(sectionStart));

	sectionStart = StatsClock::now();
	input_->Update();
	audio_->SetPaused(editor_->IsPaused()); // エディタで止めている間は、ゲームの音も止める
	audio_->Update(); // 再生が終わった音声の後始末

	// カメラ更新（F1でデバッグカメラ切り替え）。ゲーム側のOnUpdateより先に行う。
	// エディタを開いている間、デバッグカメラ（エディタカメラ）は、ビューポートを操作しているときだけ動かす
	cameraMgr_->SetDebugCameraInputEnabled(!editor_->IsEnabled() || editor_->IsViewportActive());
	cameraMgr_->Update();
	stats.SetSectionTime(StatsWindow::Section::kInput, ElapsedMs(sectionStart));

	// ゲームを進める（エディタで一時停止している間は進めない。1コマ送りのときだけ、1フレーム分進める）
	bool runGame = !editor_->IsPaused();
	if (!runGame && editor_->ConsumeStepRequest()) {
		runGame = true;
		deltaTime_ = kStepDeltaTime;
	}
	sectionStart = StatsClock::now();
	if (runGame) {
		OnUpdate();
		sceneMgr_.Update();
		debugDraw_.SaveFrame(); // 一時停止したときに、このフレームの線を出し続けられるように
	} else {
		debugDraw_.RestoreFrame(); // 止めたフレームの線（当たり判定など）を、出し続ける
	}
	stats.SetSectionTime(StatsWindow::Section::kUpdate, ElapsedMs(sectionStart));
	sectionStart = StatsClock::now();

	// ImGui の画面（調整・確認用のウィンドウ。一時停止中も作る）
	OnDrawImGui();
	sceneMgr_.DrawImGui();

	// エディタ（ビューポート・アウトライナ・詳細パネル・ログ）
	editor_->DrawUI();

	// 置いた物の、デバッグの線（骨・当たり判定など）。一時停止・停止中も出す（詳細パネルで切り替えたら、すぐに出る）。
	// ゲームを進めた後に出すので、一時停止のときに覚える線（SaveFrame）には入らない
	sceneMgr_.DrawPlacedDebug();

	// ImGuiの受付終了（シーンの更新でImGuiのウィンドウを作り終えた後）
	imgui_->End();
	stats.SetSectionTime(StatsWindow::Section::kImGui, ElapsedMs(sectionStart));
}

void Framework::Draw() {
	StatsWindow& stats = editor_->GetStats();
	StatsClock::time_point sectionStart = StatsClock::now();

	dx_->BeginFrame();

	// DescriptorHeapのセット
	auto* commandList = dx_->GetCommandList();
	srvMgr_->PreDraw();

	// エディタを開いている間は、シーンをビューポート用のテクスチャに描く
	const bool sceneOnEditorTexture = editor_->IsEnabled();
	editor_->BeginSceneRender(commandList);

	OnDraw(commandList);
	sceneMgr_.Draw(commandList);
	object3dCommon_.FlushShadows(); // 残っている足元の影（スプライトを描かないシーン）

	// 統計に出す数（デバッグ線は、描くと消えるので、その前に数える）
	StatsWindow::Counters counters;
	counters.particles = particleMgr_->GetTotalParticleCount();
	counters.debugLines = debugDraw_.GetPendingVertexCount() / 2;
	counters.inspectables = editor_->GetOutliner().GetEntryCount();
	stats.SetCounters(counters);

	// シーンの描画後に、デバッグ線をまとめて描く（ImGuiの前）
	debugDraw_.Render(commandList, *dx_->GetFrameContext()->constantBuffers, cameraMgr_->GetViewProjection());

	// 描画先を画面（バックバッファ）に戻す（エディタを開いていなければ、何もしない）
	editor_->EndSceneRender(commandList);
	if (!sceneOnEditorTexture) {
		dx_->ResolveSceneToBackBuffer(); // MSAA で描いたシーンを、画面へ（MSAA なしなら、何もしない）
	}

	imgui_->Draw();
	stats.SetSectionTime(StatsWindow::Section::kDraw, ElapsedMs(sectionStart));

	sectionStart = StatsClock::now();
	dx_->EndFrame();
	stats.SetSectionTime(StatsWindow::Section::kPresent, ElapsedMs(sectionStart));
	stats.EndFrame(rawFrameMs_);
}

void Framework::Finalize() {
	if (!initialized_) {
		return;
	}

	// 以降で解放するリソースを、GPUが使用中でないようにする（描画を2フレーム先行させているため）
	dx_->WaitIdle();

	// エディタの設定（カメラ・ウィンドウ・今のシーンなど）を、次の起動のために保存する
	editor_->SaveSettings(sceneMgr_.GetCurrentSceneName());

	imgui_->Finalize();
	editor_->Finalize(); // ビューポート用のテクスチャ（SRV の番号を返すので、srvMgr_ より先）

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
	soundLoader_->Finalize(); // 再生をすべて止めた後に、音声データを手放す
	input_->Finalize();
	psoMgr_.reset();       // ID3D12PipelineState + ID3D12RootSignature
	srvMgr_.reset();       // SRV用ディスクリプタヒープ（SRVを使う機能をすべて解放した後）

	dx_->Finalize();
	winApp_->Finalize();

	initialized_ = false;
}

} // namespace Engine
