#include "DirectXCommon.h"
#include"D3D12Util.h"
#include"DebugUtil.h"
#include"WinApp.h"

#include<cassert>
#include<thread>

#pragma comment(lib,"d3d12.lib")
#pragma comment(lib,"dxgi.lib")

namespace Engine {

	void DirectXCommon::Initialize(HWND hwnd, uint32_t width, uint32_t height) {
		//FPS固定初期化
		InitializeFixFPS();

		device_ = std::make_unique<D3D12Device>();
		device_->Initialize();

		commandContext_ = std::make_unique<CommandContext>();
		commandContext_->Initialize(device_->Get());

		frameContext_ = std::make_shared<FrameContext>();
		frameContext_->commandList = commandContext_->GetCommandList();

		// 描画ごとの定数バッファ（WVP・マテリアル）を切り出すアロケータ
		constantBufferAllocator_ = std::make_unique<ConstantBufferAllocator>();
		constantBufferAllocator_->Initialize(device_->Get(), kFrameCount);
		frameContext_->constantBuffers = constantBufferAllocator_.get();

		// MSAA の数（深度・パイプラインも、この数で作る）
		sampleCount_ = FindSupportedSampleCount(device_->Get(), kDesiredSampleCount);
		DebugUtil::Log("[DirectXCommon] MSAA: " + std::to_string(sampleCount_) + "x\n");

		swapChain_ = std::make_unique<SwapChain>();
		swapChain_->Initialize(device_->GetFactory(), device_->Get(), commandContext_->GetCommandQueue(), hwnd, width, height);

		// 深度ステンシル
		InitializeHeapsAndDepthStencil(width, height);

		frameSync_ = std::make_unique<FrameSync>();
		frameSync_->Initialize(device_->Get());

		// ビューポート / シザー
		backBufferWidth_ = width;
		backBufferHeight_ = height;
		UpdateViewport();
	}

	void DirectXCommon::UpdateViewport() {
		// ゲームは kClientWidth x kClientHeight の座標で作るので、画面の中に、縦横比を保って一番大きく収める（中央。余りは黒い帯）。
		// 描く範囲を変えるだけなので、3D はその大きさの解像度で、きれいに描かれる
		const GameScreenRect rect = WinApp::FitGameScreen(static_cast<float>(backBufferWidth_), static_cast<float>(backBufferHeight_));
		viewport_.TopLeftX = rect.left;
		viewport_.TopLeftY = rect.top;
		viewport_.Width = rect.width;
		viewport_.Height = rect.height;
		viewport_.MinDepth = 0.0f;
		viewport_.MaxDepth = 1.0f;

		scissorRect_.left = static_cast<LONG>(rect.left);
		scissorRect_.top = static_cast<LONG>(rect.top);
		scissorRect_.right = static_cast<LONG>(rect.left + rect.width);
		scissorRect_.bottom = static_cast<LONG>(rect.top + rect.height);
	}

	void DirectXCommon::Resize(uint32_t width, uint32_t height) {
		if (width == 0 || height == 0 || (width == backBufferWidth_ && height == backBufferHeight_)) {
			return;
		}
		// バックバッファと深度を、GPU が使い終わってから作り直す
		WaitIdle();
		swapChain_->Resize(device_->Get(), width, height);
		CreateDepthStencil(width, height);
		backBufferWidth_ = width;
		backBufferHeight_ = height;
		UpdateViewport();
		DebugUtil::Log("[DirectXCommon] 画面の大きさ: " + std::to_string(width) + " x " + std::to_string(height) + "\n");
	}

	void DirectXCommon::InitializeHeapsAndDepthStencil(uint32_t width, uint32_t height) {
		ID3D12Device* device = device_->Get();

		dsvDescriptorHeap_ = CreateDescriptorHeap(device, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, false);
		if (sampleCount_ > 1) {
			msaaRtvHeap_ = CreateDescriptorHeap(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, false);
		}

		descriptorSizeRTV_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		descriptorSizeDSV_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);

		CreateDepthStencil(width, height);
	}

	void DirectXCommon::CreateDepthStencil(uint32_t width, uint32_t height) {
		ID3D12Device* device = device_->Get();
		depthStencilResource_ = CreateDepthStencilTextureResource(device, static_cast<int32_t>(width), static_cast<int32_t>(height), sampleCount_);

		D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
		dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
		dsvDesc.ViewDimension = sampleCount_ > 1 ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;

		device->CreateDepthStencilView(
			depthStencilResource_.Get(),
			&dsvDesc,
			dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart());

		CreateMultisampleTarget(width, height);
	}

	void DirectXCommon::CreateMultisampleTarget(uint32_t width, uint32_t height) {
		if (sampleCount_ <= 1) {
			return;
		}
		ID3D12Device* device = device_->Get();
		const float clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
		msaaColor_ = CreateMultisampleColorResource(device, width, height, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, sampleCount_, clearColor);
		D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
		rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DMS;
		device->CreateRenderTargetView(msaaColor_.Get(), &rtvDesc, msaaRtvHeap_->GetCPUDescriptorHandleForHeapStart());

		// 1 枚にまとめる作業用（sRGB のまま、正しく混ぜてから、バックバッファ（UNORM）へ、中身をそのまま写す）。
		// ふだんは RENDER_TARGET の状態にしておく
		resolvedColor_ = CreateMultisampleColorResource(device, width, height, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 1, clearColor);
	}

	void DirectXCommon::InitializeFixFPS()
	{
		reference_ = std::chrono::steady_clock::now();
		// 高精度タイマー（1ms未満の精度で待てる）。使えない環境では nullptr のまま、スピンのみで待つ
		limiterTimer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
	}

	void DirectXCommon::UpdateFixFPS()
	{
		using Clock = std::chrono::steady_clock;
		constexpr std::chrono::microseconds kFrameTime(1000000 / 60);   // 1フレームの目標時間
		constexpr std::chrono::microseconds kSpinMargin(1500);          // 目標の直前はタイマーの誤差を避けるためスピンで待つ

		// 次フレームの目標時刻（前回の目標から積み上げるので、待機の誤差が累積しない）
		Clock::time_point target = reference_ + kFrameTime;

		Clock::time_point now = Clock::now();
		if (limiterTimer_ && target - now > kSpinMargin) {
			// 目標の少し手前までは、CPUを使わずにタイマーで寝る
			LARGE_INTEGER dueTime;
			dueTime.QuadPart = -std::chrono::duration_cast<std::chrono::nanoseconds>(target - kSpinMargin - now).count() / 100; // 100ns単位・負の値=相対時間
			SetWaitableTimer(limiterTimer_, &dueTime, 0, nullptr, nullptr, FALSE);
			WaitForSingleObject(limiterTimer_, INFINITE);
		}
		// 残りの短い時間だけスピンで待つ
		while (Clock::now() < target) {
			YieldProcessor();
		}

		// 処理落ちして大きく遅れている場合は、遅れを取り戻そうとせず現在時刻から数え直す
		now = Clock::now();
		reference_ = (now - target > kFrameTime) ? now : target;
	}

	// 今フレームが使うスロットのGPU処理が終わるまで待ち、そのスロット用のリソースへ切り替える
	void DirectXCommon::WaitForFrameSlot() {
		frameSync_->WaitFor(frameFenceValues_[frameIndex_]);
		frameContext_->frameIndex = frameIndex_;
		constantBufferAllocator_->BeginFrame(frameIndex_);
	}

	// GPUの処理がすべて完了するまで待つ
	void DirectXCommon::WaitIdle() {
		frameSync_->SignalAndWait(commandContext_->GetCommandQueue());
	}

	void DirectXCommon::BeginFrame() {
		swapChain_->UpdateBackBufferIndex();

		commandContext_->Reset(frameIndex_); // このスロットのGPU処理はWaitForFrameSlot()で完了済み
		recording_ = true;

		ID3D12GraphicsCommandList* commandList = commandContext_->GetCommandList();

		// 今フレームで使うコマンドリストをFrameContextへ反映する
		frameContext_->commandList = commandList;

		// バリア: Present → RenderTarget
		swapChain_->TransitionToRenderTarget(commandList);

		// RTV / DSV
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = swapChain_->GetCurrentRTVHandle();
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();

		// クリア（MSAA を使うときは、MSAA の描画先も）
		float clearColor[] = { 0.0f, 0.0f, 0.0f, 1.0f };
		commandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
		if (sampleCount_ > 1) {
			commandList->ClearRenderTargetView(msaaRtvHeap_->GetCPUDescriptorHandleForHeapStart(), clearColor, 0, nullptr);
		}
		commandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL,
			1.0f, 0, 0, nullptr);

		// OMセット・ビューポート / シザー
		BindSceneTarget();
		frameContext_->sceneHeight = viewport_.Height; // ゲームの画面の範囲（エディタなら、ビューポートに描くときに変わる）
	}

	void DirectXCommon::BindSceneTarget() {
		ID3D12GraphicsCommandList* commandList = commandContext_->GetCommandList();
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = sampleCount_ > 1 ? msaaRtvHeap_->GetCPUDescriptorHandleForHeapStart() : swapChain_->GetCurrentRTVHandle();
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
		commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);
		commandList->RSSetViewports(1, &viewport_);
		commandList->RSSetScissorRects(1, &scissorRect_);
	}

	void DirectXCommon::BindBackBuffer() {
		// バックバッファ（ImGui などを描く）。MSAA を使うときは、深度の MSAA の数が合わないので、深度なし
		ID3D12GraphicsCommandList* commandList = commandContext_->GetCommandList();
		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = swapChain_->GetCurrentRTVHandle();
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
		commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, sampleCount_ > 1 ? nullptr : &dsvHandle);
		commandList->RSSetViewports(1, &viewport_);
		commandList->RSSetScissorRects(1, &scissorRect_);
	}

	void DirectXCommon::ResolveSceneToBackBuffer() {
		if (sampleCount_ <= 1) {
			return; // バックバッファに、直接描いている
		}
		ID3D12GraphicsCommandList* commandList = commandContext_->GetCommandList();
		ID3D12Resource* backBuffer = swapChain_->GetCurrentResource();
		// MSAA → 1 枚にまとめる（sRGB で）→ バックバッファへ写す
		TransitionResource(commandList, msaaColor_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
		TransitionResource(commandList, resolvedColor_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_DEST);
		commandList->ResolveSubresource(resolvedColor_.Get(), 0, msaaColor_.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
		TransitionResource(commandList, resolvedColor_.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
		TransitionResource(commandList, backBuffer, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
		commandList->CopyResource(backBuffer, resolvedColor_.Get());
		TransitionResource(commandList, backBuffer, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
		TransitionResource(commandList, resolvedColor_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
		TransitionResource(commandList, msaaColor_.Get(), D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
		BindBackBuffer();
	}

	void DirectXCommon::EndFrame() {
		ID3D12GraphicsCommandList* commandList = commandContext_->GetCommandList();

		// バリア: RenderTarget → Present
		swapChain_->TransitionToPresent(commandList);

		// コマンドリストを閉じて実行
		commandContext_->CloseAndExecute();
		recording_ = false;

		// フェンスをシグナルして、このスロットのGPU完了を示す値を記録する（待つのは、次にこのスロットを使う時）
		frameFenceValues_[frameIndex_] = frameSync_->Signal(commandContext_->GetCommandQueue());

		// Present
		swapChain_->Present();

		// 次のフレームのスロットへ進む
		frameIndex_ = (frameIndex_ + 1) % kFrameCount;

		//FPS固定
		UpdateFixFPS();
	}

	// 記録済みのコマンドを即座にGPUへ投入し、完了するまで待つ（初期化処理など、次の描画フレームを待たずに結果が必要な場合に使う）
	void DirectXCommon::FlushCommands() {
		commandContext_->CloseAndExecute();
		recording_ = false;
		frameSync_->SignalAndWait(commandContext_->GetCommandQueue());
		// リセットは次の BeginFrame() に委ねる（Close 済みなので安全）
	}

	// フレーム外でコマンドを記録できるよう、Close済みのコマンドリストをリセットして開く
	void DirectXCommon::BeginUpload() {
		commandContext_->Reset(frameIndex_); // このスロットのGPU処理はWaitForFrameSlot()で完了済み
		recording_ = true;
		frameContext_->commandList = commandContext_->GetCommandList();
	}

	void DirectXCommon::Finalize() {
		// Present後にDXGIが投入したGPU作業（バックバッファのcomposite等）も含めて完了を待つ
		frameSync_->SignalAndWait(commandContext_->GetCommandQueue());
		frameSync_->Finalize();
		if (limiterTimer_) {
			CloseHandle(limiterTimer_);
			limiterTimer_ = nullptr;
		}

		// コマンドリスト解放後にダングリングポインタが残らないようにする
		frameContext_->commandList = nullptr;
		frameContext_->constantBuffers = nullptr;
		constantBufferAllocator_.reset();

		// デバイスより先に解放が必要な ComPtr を、ここで明示的に解放する（デバイスの解放は最後）
		depthStencilResource_.Reset();
		dsvDescriptorHeap_.Reset();
		msaaColor_.Reset();
		resolvedColor_.Reset();
		msaaRtvHeap_.Reset();
		swapChain_->Finalize();
		commandContext_->Finalize();
		device_->Finalize();
	}

} // namespace Engine
