#include "WinApp.h"
#include "ImGuiManager.h"

#include"DebugUtil.h"

#include <timeapi.h>

#pragma comment(lib,"winmm.lib")

namespace Engine {

	/// <summary>
	/// ウィンドウメッセージを処理するウィンドウプロシージャ
	/// </summary>
	/// <param name="hwnd">メッセージの送信先ウィンドウハンドル</param>
	/// <param name="msg">メッセージの種類</param>
	/// <param name="wparam">メッセージの追加情報</param>
	/// <param name="lparam">メッセージの追加情報</param>
	/// <returns>メッセージ処理結果</returns>
	LRESULT CALLBACK WinApp::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
		// ImGui用ウィンドウプロシージャ呼び出し（ImGuiが処理したメッセージは、ゲーム側に渡さない）
		if (ImGuiManager::WndProcHandler(hwnd, msg, wparam, lparam)) {
			return true;
		}

		// このウィンドウの WinApp（CreateWindow に渡したものを、WM_NCCREATE で覚える）
		if (msg == WM_NCCREATE) {
			const CREATESTRUCT* create = reinterpret_cast<const CREATESTRUCT*>(lparam);
			SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
		}
		if (WinApp* app = reinterpret_cast<WinApp*>(GetWindowLongPtr(hwnd, GWLP_USERDATA))) {
			bool handled = false;
			const LRESULT result = app->HandleMessage(hwnd, msg, wparam, lparam, handled);
			if (handled) {
				return result;
			}
		}

		// メッセージに応じてゲーム固有の処理を行う
		switch (msg) {
			// ウィンドウが破棄された
		case WM_DESTROY:
			// OSに対して、アプリの終了を伝える
			PostQuitMessage(0);
			return 0;
		}

		// 標準のメッセージ処理を行う
		return DefWindowProc(hwnd, msg, wparam, lparam);
	}

	LRESULT WinApp::HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, bool& handled) {
		switch (msg) {
		case WM_SIZE:
			// 大きさが変わった: 描画の合間に、描画先を作り直す（最小化したときは、作り直さない）
			if (wparam != SIZE_MINIMIZED && LOWORD(lparam) > 0 && HIWORD(lparam) > 0) {
				resizePending_ = true;
				pendingWidth_ = LOWORD(lparam);
				pendingHeight_ = HIWORD(lparam);
			}
			break;

		case WM_GETMINMAXINFO: {
			// 枠をドラッグして小さくできる限度
			RECT minRect = { 0, 0, kMinClientWidth, kMinClientHeight };
			AdjustWindowRect(&minRect, static_cast<DWORD>(GetWindowLongPtr(hwnd, GWL_STYLE)), FALSE);
			MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lparam);
			info->ptMinTrackSize.x = minRect.right - minRect.left;
			info->ptMinTrackSize.y = minRect.bottom - minRect.top;
			handled = true;
			return 0;
		}

		case WM_KEYDOWN:
			// F11: 全画面の切り替え（押しっぱなしの繰り返しは無視する）
			if (wparam == VK_F11 && (lparam & (1 << 30)) == 0) {
				ToggleFullscreen();
				handled = true;
				return 0;
			}
			break;

		case WM_SYSKEYDOWN:
			// Alt+Enter: 全画面の切り替え（Windows の「ピッ」という音を鳴らさないよう、ここで受け取る）
			if (wparam == VK_RETURN && (lparam & (1 << 29)) != 0) {
				if ((lparam & (1 << 30)) == 0) {
					ToggleFullscreen();
				}
				handled = true;
				return 0;
			}
			break;

		case WM_SYSCHAR:
			// Alt+Enter の文字（これも、音を鳴らさないよう受け取る）
			if (wparam == VK_RETURN) {
				handled = true;
				return 0;
			}
			break;
		}
		return 0;
	}

	GameScreenRect WinApp::FitGameScreen(float clientWidth, float clientHeight) {
		GameScreenRect rect;
		if (clientWidth <= 0.0f || clientHeight <= 0.0f) {
			return rect;
		}
		const float scaleX = clientWidth / static_cast<float>(kClientWidth);
		const float scaleY = clientHeight / static_cast<float>(kClientHeight);
		const float scale = scaleX < scaleY ? scaleX : scaleY;
		// ぼやけないよう、ピクセルの境目にそろえる
		rect.width = static_cast<float>(static_cast<int32_t>(static_cast<float>(kClientWidth) * scale + 0.5f));
		rect.height = static_cast<float>(static_cast<int32_t>(static_cast<float>(kClientHeight) * scale + 0.5f));
		rect.left = static_cast<float>(static_cast<int32_t>((clientWidth - rect.width) * 0.5f));
		rect.top = static_cast<float>(static_cast<int32_t>((clientHeight - rect.height) * 0.5f));
		return rect;
	}

	void WinApp::GetClientSize(uint32_t& width, uint32_t& height) const {
		RECT rect{};
		if (hwnd_ == nullptr || !GetClientRect(hwnd_, &rect)) {
			width = 0;
			height = 0;
			return;
		}
		width = static_cast<uint32_t>(rect.right - rect.left);
		height = static_cast<uint32_t>(rect.bottom - rect.top);
	}

	bool WinApp::ConsumeResize(uint32_t& width, uint32_t& height) {
		if (!resizePending_) {
			return false;
		}
		resizePending_ = false;
		width = pendingWidth_;
		height = pendingHeight_;
		return true;
	}

	WindowState WinApp::GetWindowState() const {
		WindowState state;
		WINDOWPLACEMENT placement{};
		placement.length = sizeof(placement);
		if (fullscreen_) {
			placement = windowedPlacement_; // 全画面にする前の位置と大きさ
		} else if (hwnd_ == nullptr || !GetWindowPlacement(hwnd_, &placement)) {
			return state;
		}
		state.left = placement.rcNormalPosition.left;
		state.top = placement.rcNormalPosition.top;
		state.width = placement.rcNormalPosition.right - placement.rcNormalPosition.left;
		state.height = placement.rcNormalPosition.bottom - placement.rcNormalPosition.top;
		state.maximized = placement.showCmd == SW_SHOWMAXIMIZED || (placement.flags & WPF_RESTORETOMAXIMIZED) != 0;
		state.fullscreen = fullscreen_;
		return state;
	}

	void WinApp::ApplyWindowState(const WindowState& state) {
		if (hwnd_ == nullptr) {
			return;
		}
		if (fullscreen_) {
			ToggleFullscreen(); // いったん元のウィンドウに戻してから、位置と大きさを決める
		}
		if (state.width >= kMinClientWidth && state.height >= kMinClientHeight) {
			WINDOWPLACEMENT placement{};
			placement.length = sizeof(placement);
			if (GetWindowPlacement(hwnd_, &placement)) {
				placement.rcNormalPosition = { state.left, state.top, state.left + state.width, state.top + state.height };
				placement.showCmd = state.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
				SetWindowPlacement(hwnd_, &placement);
			}
		}
		if (state.fullscreen) {
			ToggleFullscreen();
		}
	}

	void WinApp::ToggleFullscreen() {
		if (hwnd_ == nullptr) {
			return;
		}
		if (!fullscreen_) {
			// 今の位置と大きさ・ウィンドウの種類を覚えてから、枠をなくして、今いるモニター全体に広げる
			MONITORINFO monitor{};
			monitor.cbSize = sizeof(monitor);
			windowedPlacement_.length = sizeof(windowedPlacement_);
			if (!GetWindowPlacement(hwnd_, &windowedPlacement_) ||
				!GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &monitor)) {
				return;
			}
			windowedStyle_ = GetWindowLongPtr(hwnd_, GWL_STYLE);
			SetWindowLongPtr(hwnd_, GWL_STYLE, windowedStyle_ & ~static_cast<LONG_PTR>(WS_OVERLAPPEDWINDOW));
			// モニターより、下に 1 ピクセルだけ大きくする。ぴったり同じ大きさだと、Windows が画面へ直接出す経路（Independent Flip）に
			// 切り替え、環境によって色が白っぽく（黒が浮いて）見えるため。ふつうのウィンドウと同じ経路で出すと、色が変わらない
			SetWindowPos(hwnd_, HWND_TOP,
				monitor.rcMonitor.left, monitor.rcMonitor.top,
				monitor.rcMonitor.right - monitor.rcMonitor.left, monitor.rcMonitor.bottom - monitor.rcMonitor.top + 1,
				SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
			fullscreen_ = true;
			DebugUtil::Log("[WinApp] 全画面にしました（F11 で戻す）\n");
		} else {
			// 元のウィンドウの種類・位置と大きさに戻す（最大化していたなら、最大化に戻る）
			SetWindowLongPtr(hwnd_, GWL_STYLE, windowedStyle_);
			SetWindowPlacement(hwnd_, &windowedPlacement_);
			SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
				SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
			fullscreen_ = false;
			DebugUtil::Log("[WinApp] 全画面を戻しました\n");
		}
	}

	void WinApp::Initialize(const wchar_t* title) {

		// COM初期化（Finalize の CoUninitialize と対応）
		HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		(void)hr;

		//ウィンドウクラスの設定
		WNDCLASS wc{};

		// インスタンスハンドル
		hInstance_ = GetModuleHandle(nullptr);

		// ウィンドウプロシージャ
		wc.lpfnWndProc = WindowProc;

		// ウィンドウクラス名
		wc.lpszClassName = kWindowClassName;

		// インスタンスハンドル
		wc.hInstance = hInstance_;

		// カーソル
		wc.hCursor = LoadCursor(nullptr, IDC_ARROW);

		// ウィンドウクラスを登録する
		RegisterClass(&wc);

		// 枠のドラッグでの大きさの変更・最大化（□）ができる、ふつうのウィンドウ
		constexpr DWORD kWindowStyle = WS_OVERLAPPEDWINDOW;

		// ウィンドウサイズを表す構造体にクライアント領域を入れる
		RECT wrc = { 0, 0, kClientWidth, kClientHeight };

		// クライアント領域を元に実際のサイズにwrcを変更してもらう
		AdjustWindowRect(&wrc, kWindowStyle, false);

		// ウィンドウの生成
		hwnd_ = CreateWindow(
			wc.lpszClassName,          // 利用するクラス名
			title,                     // タイトルバーの文字（ゲーム側で決める）
			kWindowStyle,              // ウィンドウスタイル（サイズ変更・最大化ができる）
			CW_USEDEFAULT,             // 表示X座標 (WindowsOSに任せる)
			CW_USEDEFAULT,             // 表示Y座標 (WindowsOSに任せる)
			wrc.right - wrc.left,      // ウィンドウ横幅
			wrc.bottom - wrc.top,      // ウィンドウ縦幅
			nullptr,                   // 親ウィンドウハンドル
			nullptr,                   // メニューハンドル
			wc.hInstance,              // インスタンスハンドル
			this                       // オプション（WindowProc で、この WinApp を使うため）
		);

		// ウィンドウを表示する
		ShowWindow(hwnd_, SW_SHOW);
		// 描画先は kClientWidth x kClientHeight で作るので、それと違う大きさになっていたら（画面の拡大率など）、最初のフレームで作り直す
		uint32_t clientWidth = 0;
		uint32_t clientHeight = 0;
		GetClientSize(clientWidth, clientHeight);
		resizePending_ = clientWidth > 0 && clientHeight > 0 && (clientWidth != static_cast<uint32_t>(kClientWidth) || clientHeight != static_cast<uint32_t>(kClientHeight));
		pendingWidth_ = clientWidth;
		pendingHeight_ = clientHeight;

		DebugUtil::Log("ShowWindow called\n");

		//システムタイマーの分解能を上げる
		timeBeginPeriod(1);
	}

	bool WinApp::ProcessMessage() {
		// 溜まっているメッセージを全て処理する（1フレームに1件ずつだと、入力が多いときに処理が遅れる）
		MSG msg{};
		while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
			if (msg.message == WM_QUIT) {
				return true;
			}
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
		return false;
	}

	void WinApp::Finalize() {
		// ×ボタンで閉じた場合は WM_DESTROY の時点で破棄済みなので、まだ存在するときだけ破棄する
		if (hwnd_ && IsWindow(hwnd_)) {
			DestroyWindow(hwnd_);
		}
		hwnd_ = nullptr;

		// ウィンドウを破棄した後でないと登録解除できない
		UnregisterClass(kWindowClassName, hInstance_);

		CoUninitialize();
	}

} // namespace Engine
