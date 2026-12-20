#include "ImGuiManager.h"

#ifdef USE_IMGUI
#include "WinApp.h"
#include "DirectXCommon.h"
#include "Graphics/SrvManager.h"

// imgui_impl_win32.h では宣言がコメントアウトされているので、自分で宣言する
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

// USE_IMGUI が定義されていないビルド（Release）では、どの関数も何もしない。
// 呼び出し側は #ifdef を書かずに、いつでも呼んでよい

namespace Engine {

ImGuiManager* ImGuiManager::GetInstance() {
	static ImGuiManager instance;
	return &instance;
}

// ImGui本体・Win32・DX12それぞれのバックエンドを初期化する
void ImGuiManager::Initialize([[maybe_unused]] WinApp* winApp, [[maybe_unused]] DirectXCommon* dxCommon, [[maybe_unused]] SrvManager* srvManager) {
#ifdef USE_IMGUI
	if (initialized_) return;

	dxCommon_ = dxCommon;

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGui::StyleColorsDark();

	ImGui_ImplWin32_Init(winApp->GetHwnd());

	srvManager_ = srvManager;

	// ImGui 1.92 以降はフォントテクスチャを動的に作り直すため、
	// SRVの番号は SrvManager から必要な分だけ確保・返却する
	ImGui_ImplDX12_InitInfo initInfo{};
	initInfo.Device = dxCommon->GetDevice();
	initInfo.CommandQueue = dxCommon->GetCommandQueue(); // テクスチャのアップロードに使用
	initInfo.NumFramesInFlight = 2; // フレーム数（DirectXCommon のバックバッファ数と合わせる）
	initInfo.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
	initInfo.UserData = this;
	initInfo.SrvDescriptorHeap = srvManager->GetDescriptorHeap();
	initInfo.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* outCpu, D3D12_GPU_DESCRIPTOR_HANDLE* outGpu) {
		ImGuiManager* self = static_cast<ImGuiManager*>(info->UserData);
		const uint32_t index = self->srvManager_->Allocate();
		*outCpu = self->srvManager_->GetCPUDescriptorHandle(index);
		*outGpu = self->srvManager_->GetGPUDescriptorHandle(index);
		self->srvIndices_[outCpu->ptr] = index;
	};
	initInfo.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE) {
		ImGuiManager* self = static_cast<ImGuiManager*>(info->UserData);
		if (auto it = self->srvIndices_.find(cpu.ptr); it != self->srvIndices_.end()) {
			self->srvManager_->Free(it->second);
			self->srvIndices_.erase(it);
		}
	};
	ImGui_ImplDX12_Init(&initInfo);

	initialized_ = true;
#endif
}

void ImGuiManager::Begin() {
#ifdef USE_IMGUI
	ImGui_ImplDX12_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
#endif
}

void ImGuiManager::End() {
#ifdef USE_IMGUI
	//描画前準備（このフレームのウィンドウの内容を確定して、描画データを作る）
	ImGui::Render();
#endif
}

void ImGuiManager::Draw() {
#ifdef USE_IMGUI
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();

	//ディスクリプタヒープの配列をセットするコマンド（ヒープは SrvManager が持っている）
	srvManager_->PreDraw();
	//描画コマンドを発行
	ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commandList);
#endif
}

bool ImGuiManager::WantCaptureKeyboard() const {
#ifdef USE_IMGUI
	return initialized_ && ImGui::GetIO().WantCaptureKeyboard;
#else
	return false;
#endif
}

bool ImGuiManager::WantCaptureMouse() const {
#ifdef USE_IMGUI
	return initialized_ && ImGui::GetIO().WantCaptureMouse;
#else
	return false;
#endif
}

bool ImGuiManager::WndProcHandler([[maybe_unused]] HWND hwnd, [[maybe_unused]] UINT msg, [[maybe_unused]] WPARAM wparam, [[maybe_unused]] LPARAM lparam) {
#ifdef USE_IMGUI
	// ImGuiの初期化前（ウィンドウ作成中など）に呼ばれても、ImGui側で何もせず false になる
	return ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam) != 0;
#else
	return false;
#endif
}

void ImGuiManager::Finalize() {
#ifdef USE_IMGUI
	if (!initialized_) return;

	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
	srvIndices_.clear();

	initialized_ = false;
#endif
}

} // namespace Engine
