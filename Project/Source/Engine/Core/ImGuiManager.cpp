#include "ImGuiManager.h"

#ifdef USE_IMGUI
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>

#include "WinApp.h"
#include "DirectXCommon.h"
#include "Graphics/SrvManager.h"

// imgui_impl_win32.h では宣言がコメントアウトされているので、自分で宣言する
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

#ifdef USE_IMGUI
namespace {

// 英数字を表示するフォント（Inter、SIL Open Font License。Resource/Font/OFL_Inter.txt）
constexpr const char* kLatinFontPath = "Resource/Font/Inter-Regular.ttf";
// 英数字の文字の大きさ（ピクセル）。英数字のフォントが見つからないときは、ImGui の既定のフォント（13px）を使う
constexpr float kLatinFontSize = 15.0f;
constexpr float kDefaultFontSize = 13.0f;
// 日本語を表示するフォント（BIZ UDPゴシック、SIL Open Font License。Resource/Font/OFL_BIZUDPGothic.txt）
constexpr const char* kJapaneseFontPath = "Resource/Font/BIZUDPGothic-Regular.ttf";
// 上のフォントが見つからないときに使う、Windows に入っている日本語フォント
constexpr const char* kFallbackJapaneseFontPath = "C:/Windows/Fonts/meiryo.ttc";
// 日本語の文字の大きさ（英数字に対する倍率）と、上下の位置の調整（基準の大きさでのピクセル。英数字の並びに合わせる）
constexpr float kJapaneseScale = 1.0f;
constexpr float kJapaneseOffsetY = 0.0f;

// エディタの配色（キャンバスの「案E Steel Gray」。基準の緑は #86D9C4）
constexpr uint32_t kBg = 0x36393B;          // 背景
constexpr uint32_t kPanel = 0x3E4244;       // パネル・メニューバー
constexpr uint32_t kFrame = 0x4B5052;       // 入力欄
constexpr uint32_t kFrameHover = 0x575D5F;  // 入力欄（ホバー）
constexpr uint32_t kBorder = 0x5A6062;      // 枠線
constexpr uint32_t kText = 0xF1F3F3;        // 文字
constexpr uint32_t kTextDim = 0xB3BABB;     // 弱い文字
constexpr uint32_t kTitle = 0x2C2F31;       // タイトル・タブ列
constexpr uint32_t kButton = 0x474E4F;      // ボタン・見出し
constexpr uint32_t kHover = 0x3A6A5E;       // ホバー・選択中（基準の緑と同じ色味の、少し深い緑。白い文字が読める暗さ）
constexpr uint32_t kPressed = 0x6A9A8F;     // 押している間（基準の緑を灰色に 55% 混ぜた色。白い文字も濃い文字も読める）
constexpr uint32_t kAccent = 0x86D9C4;      // 基準の緑（チェック・スライダー・選択中のタブの線・- / + のボタン）
constexpr uint32_t kAccentLight = 0xA4E2D3; // 基準の緑を明るく
constexpr uint32_t kOnAccent = 0x14171A;    // アクセントカラーの上の文字（白い文字は、明るい緑の上では読めない）

// sRGB の値（0〜1）を、リニアの値にする
float SrgbToLinear(float c) {
	return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

// 16進の色（0xRRGGBB）と不透明度から、ImGui の色を作る（まだ sRGB のまま。最後に ApplyEditorStyle でまとめてリニアにする）
ImVec4 Hex(uint32_t rgb, float alpha = 1.0f) {
	return ImVec4(static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
		static_cast<float>(rgb & 0xFF) / 255.0f, alpha);
}

// 16進の色から、そのまま描画に使える ImGui の色を作る（リニアの値にする。PushStyleColor 用）
ImVec4 ThemeColor(uint32_t rgb, float alpha = 1.0f) {
	const ImVec4 color = Hex(rgb, alpha);
	return ImVec4(SrgbToLinear(color.x), SrgbToLinear(color.y), SrgbToLinear(color.z), color.w);
}

// エディタの見た目（形と配色）を設定する
void ApplyEditorStyle() {
	ImGui::StyleColorsDark(); // ここで指定しない項目は、ImGui の既定の暗い配色のまま
	ImGuiStyle& style = ImGui::GetStyle();

	// 形: 角を少し丸め、余白を少し広げる
	style.WindowPadding = ImVec2(10.0f, 10.0f);
	style.FramePadding = ImVec2(8.0f, 4.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);
	style.WindowRounding = 4.0f;
	style.ChildRounding = 4.0f;
	style.PopupRounding = 4.0f;
	style.FrameRounding = 3.0f;
	style.GrabRounding = 2.0f;
	style.TabRounding = 4.0f;
	style.ScrollbarRounding = 6.0f;
	style.WindowBorderSize = 1.0f;
	style.FrameBorderSize = 0.0f;
	style.TabBorderSize = 0.0f;

	ImVec4* colors = style.Colors;
	colors[ImGuiCol_Text] = Hex(kText);
	colors[ImGuiCol_TextDisabled] = Hex(kTextDim);
	colors[ImGuiCol_WindowBg] = Hex(kBg);
	colors[ImGuiCol_ChildBg] = Hex(kPanel);
	colors[ImGuiCol_PopupBg] = Hex(kPanel, 0.98f);
	colors[ImGuiCol_Border] = Hex(kBorder);
	colors[ImGuiCol_BorderShadow] = Hex(0x000000, 0.0f);
	colors[ImGuiCol_FrameBg] = Hex(kFrame);
	colors[ImGuiCol_FrameBgHovered] = Hex(kFrameHover);
	colors[ImGuiCol_FrameBgActive] = Hex(kHover);
	colors[ImGuiCol_TitleBg] = Hex(kTitle);
	colors[ImGuiCol_TitleBgActive] = Hex(kButton);
	colors[ImGuiCol_TitleBgCollapsed] = Hex(kTitle, 0.75f);
	colors[ImGuiCol_MenuBarBg] = Hex(kPanel);
	colors[ImGuiCol_ScrollbarBg] = Hex(kTitle, 0.6f);
	colors[ImGuiCol_ScrollbarGrab] = Hex(kFrameHover);
	colors[ImGuiCol_ScrollbarGrabHovered] = Hex(kHover);
	colors[ImGuiCol_ScrollbarGrabActive] = Hex(kAccent);
	colors[ImGuiCol_CheckMark] = Hex(kAccent);
	colors[ImGuiCol_CheckboxSelectedBg] = Hex(kFrame);
	colors[ImGuiCol_SliderGrab] = Hex(kAccent);
	colors[ImGuiCol_SliderGrabActive] = Hex(kAccentLight);
	colors[ImGuiCol_Button] = Hex(kButton);
	colors[ImGuiCol_ButtonHovered] = Hex(kHover);
	colors[ImGuiCol_ButtonActive] = Hex(kPressed);
	colors[ImGuiCol_Header] = Hex(kButton);
	colors[ImGuiCol_HeaderHovered] = Hex(kHover);
	colors[ImGuiCol_HeaderActive] = Hex(kPressed);
	colors[ImGuiCol_Separator] = Hex(kBorder);
	colors[ImGuiCol_SeparatorHovered] = Hex(kHover);
	colors[ImGuiCol_SeparatorActive] = Hex(kAccent);
	colors[ImGuiCol_ResizeGrip] = Hex(kAccent, 0.20f);
	colors[ImGuiCol_ResizeGripHovered] = Hex(kAccent, 0.60f);
	colors[ImGuiCol_ResizeGripActive] = Hex(kAccent, 0.90f);
	colors[ImGuiCol_InputTextCursor] = Hex(kText);
	colors[ImGuiCol_TabHovered] = Hex(kHover);
	colors[ImGuiCol_Tab] = Hex(kPanel);
	colors[ImGuiCol_TabSelected] = Hex(kButton);
	colors[ImGuiCol_TabSelectedOverline] = Hex(kAccent);
	colors[ImGuiCol_TabDimmed] = Hex(kTitle);
	colors[ImGuiCol_TabDimmedSelected] = Hex(kPanel);
	colors[ImGuiCol_TabDimmedSelectedOverline] = Hex(kBorder);
	colors[ImGuiCol_DockingPreview] = Hex(kAccent, 0.55f);
	colors[ImGuiCol_DockingEmptyBg] = Hex(kTitle);
	colors[ImGuiCol_PlotLines] = Hex(kTextDim);
	colors[ImGuiCol_PlotLinesHovered] = Hex(kAccent);
	colors[ImGuiCol_PlotHistogram] = Hex(kAccent);
	colors[ImGuiCol_PlotHistogramHovered] = Hex(kAccentLight);
	colors[ImGuiCol_TableHeaderBg] = Hex(kButton);
	colors[ImGuiCol_TableBorderStrong] = Hex(kBorder);
	colors[ImGuiCol_TableBorderLight] = Hex(kFrame);
	colors[ImGuiCol_TableRowBg] = Hex(0x000000, 0.0f);
	colors[ImGuiCol_TableRowBgAlt] = Hex(0xFFFFFF, 0.04f);
	colors[ImGuiCol_TextLink] = Hex(kAccentLight);
	colors[ImGuiCol_TextSelectedBg] = Hex(kAccent, 0.35f);
	colors[ImGuiCol_TreeLines] = Hex(kBorder);
	colors[ImGuiCol_DragDropTarget] = Hex(kAccent);
	colors[ImGuiCol_DragDropTargetBg] = Hex(kAccent, 0.15f);
	colors[ImGuiCol_UnsavedMarker] = Hex(kAccentLight);
	colors[ImGuiCol_NavCursor] = Hex(kAccent);
	colors[ImGuiCol_NavWindowingHighlight] = Hex(0xFFFFFF, 0.70f);
	colors[ImGuiCol_NavWindowingDimBg] = Hex(0x000000, 0.35f);
	colors[ImGuiCol_ModalWindowDimBg] = Hex(0x000000, 0.45f);

	// ImGui は sRGB の描画先（バックバッファの RTV）に描くので、出力の色はさらに sRGB に変換されて明るくなる。
	// 指定した色がそのまま画面に出るよう、すべての色をリニアの値に直しておく（不透明度はそのまま）
	for (int i = 0; i < ImGuiCol_COUNT; ++i) {
		colors[i].x = SrgbToLinear(colors[i].x);
		colors[i].y = SrgbToLinear(colors[i].y);
		colors[i].z = SrgbToLinear(colors[i].z);
	}
}

// フォントを読み込む。英数字は Inter で表示し、Inter にない文字（日本語）だけを、日本語のフォントから表示する（2つのフォントを1つにまとめる）
void LoadFonts() {
	ImGuiIO& io = ImGui::GetIO();

	// 英数字（Inter。見つからなければ ImGui の既定のフォント）
	float baseSize = kLatinFontSize;
	std::error_code error;
	if (!std::filesystem::exists(kLatinFontPath, error) || io.Fonts->AddFontFromFileTTF(kLatinFontPath, kLatinFontSize) == nullptr) {
		baseSize = kDefaultFontSize;
		ImFontConfig defaultConfig;
		defaultConfig.SizePixels = kDefaultFontSize;
		defaultConfig.PixelSnapH = true; // 設定を渡さないときの既定と同じ（文字の位置を、ピクセルにそろえる）
		io.Fonts->AddFontDefault(&defaultConfig);
	}
	ImGui::GetStyle().FontSizeBase = baseSize;

	// 日本語のフォントを、英数字のフォントに足す（MergeMode）。同じ文字は先に読んだ英数字のフォントが使われる。
	// ImGui 1.92 以降は、使う文字をその都度フォントから作るので、日本語の文字の範囲（GlyphRanges）は指定しなくてよい
	ImFontConfig config;
	config.MergeMode = true;
	config.GlyphOffset = ImVec2(0.0f, kJapaneseOffsetY);
	const float japaneseSize = baseSize * kJapaneseScale; // 英数字のフォントの大きさとの比で、日本語の文字の大きさが決まる
	for (const char* path : { kJapaneseFontPath, kFallbackJapaneseFontPath }) {
		if (std::filesystem::exists(path, error) && io.Fonts->AddFontFromFileTTF(path, japaneseSize, &config) != nullptr) {
			return;
		}
	}
	// 日本語のフォントが見つからない: 英数字だけ（日本語は表示されない）
}

} // namespace
#endif

// USE_IMGUI が定義されていないビルド（Release）では、どの関数も何もしない。
// 呼び出し側は #ifdef を書かずに、いつでも呼んでよい

namespace Engine {

// ImGui本体・Win32・DX12それぞれのバックエンドを初期化する
void ImGuiManager::Initialize([[maybe_unused]] WinApp* winApp, [[maybe_unused]] DirectXCommon* dxCommon, [[maybe_unused]] SrvManager* srvManager) {
#ifdef USE_IMGUI
	if (initialized_) return;

	dxCommon_ = dxCommon;

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ApplyEditorStyle(); // 配色と形
	LoadFonts();        // 英数字は Inter、日本語は BIZ UDPゴシック

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable; // ウィンドウを、ドッキングして並べられるようにする（エディタ）
	io.ConfigWindowsMoveFromTitleBarOnly = true;      // ウィンドウはタイトルバーでだけ動かす（ビューポートの上のドラッグで、ウィンドウが動かないように）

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
	// 数の入力欄（DragFloat・SliderFloat・InputFloat などに、キーボードで打つとき）は、打っている間も値に入れる。
	// ImGui 1.92.9 からの初期値では、Enter・Tab・ほかを選ぶまで値に入らないため、
	// 打ってすぐ Ctrl+S で保存すると前の値のまま保存され、打っている途中で別の物を選ぶと、打った値が捨てられていた
	ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar, true);
#endif
}

void ImGuiManager::End() {
#ifdef USE_IMGUI
	ImGui::PopItemFlag(); // Begin で入れたもの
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

#ifdef USE_IMGUI
namespace ImGuiEx {

bool InputInt(const char* label, int* value, int step) {
	const ImGuiStyle& style = ImGui::GetStyle();
	const float buttonSize = ImGui::GetFrameHeight();
	const float spacing = style.ItemInnerSpacing.x;
	bool changed = false;

	ImGui::PushID(label);
	ImGui::BeginGroup();

	// 入力欄（ImGui の - / + は出さず、自分のボタンの分だけ狭くする）
	ImGui::SetNextItemWidth((std::max)(1.0f, ImGui::CalcItemWidth() - (buttonSize + spacing) * 2.0f));
	changed |= ImGui::InputInt("##value", value, 0, 0);

	// - / + のボタン（アクセントカラー。上の文字は濃い色。押し続けると、連続で変わる）
	ImGui::PushStyleColor(ImGuiCol_Button, ThemeColor(kAccent));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ThemeColor(kAccentLight));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ThemeColor(kPressed));
	ImGui::PushStyleColor(ImGuiCol_Text, ThemeColor(kOnAccent));
	ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
	ImGui::SameLine(0.0f, spacing);
	if (ImGui::Button("-", ImVec2(buttonSize, buttonSize))) {
		*value -= step;
		changed = true;
	}
	ImGui::SameLine(0.0f, spacing);
	if (ImGui::Button("+", ImVec2(buttonSize, buttonSize))) {
		*value += step;
		changed = true;
	}
	ImGui::PopItemFlag();
	ImGui::PopStyleColor(4);

	// ラベル（ImGui の入力欄と同じく右側に。"##" から後ろは表示しない）
	const char* labelEnd = std::strstr(label, "##");
	if (labelEnd == nullptr) {
		labelEnd = label + std::strlen(label);
	}
	if (labelEnd != label) {
		ImGui::SameLine(0.0f, spacing);
		ImGui::TextUnformatted(label, labelEnd);
	}

	ImGui::EndGroup();
	ImGui::PopID();
	return changed;
}

} // namespace ImGuiEx
#endif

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
