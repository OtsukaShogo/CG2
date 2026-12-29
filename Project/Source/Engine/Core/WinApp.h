#pragma once
#include<cstdint>
#include <Windows.h>

namespace Engine {

/// <summary>
/// ウィンドウの中で、ゲーム画面（16:9）を表示する矩形（クライアント領域のピクセル）
/// </summary>
struct GameScreenRect {
	float left = 0.0f;
	float top = 0.0f;
	float width = 0.0f;
	float height = 0.0f;
};

/// <summary>
/// ウィンドウの位置・大きさ（エディタの設定に保存して、次の起動で戻す）
/// </summary>
struct WindowState {
	int32_t left = 0;         //!< 元の大きさのときの、ウィンドウの左上（作業領域の座標）
	int32_t top = 0;
	int32_t width = 0;        //!< 元の大きさのときの、ウィンドウの幅（枠を含む）
	int32_t height = 0;
	bool maximized = false;   //!< 最大化しているか
	bool fullscreen = false;  //!< 枠なしの全画面か
};

/// <summary>
/// Windowsのウィンドウ生成・メッセージ処理を管理するクラス。
/// ウィンドウは、枠のドラッグで大きさを変えられ、□で最大化できる。F11（または Alt+Enter）で、枠なしの全画面と切り替える。
/// ゲームは、ウィンドウの大きさによらず kClientWidth x kClientHeight の座標で作り、縦横比を保って拡大して表示する（余りは黒い帯）
/// </summary>
class WinApp
{
public://静的メンバ関数
	static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

public:
	WinApp() = default;
	~WinApp() = default;

	//コピー禁止
	WinApp(const WinApp&) = delete;
	WinApp& operator=(const WinApp&) = delete;

	/// <summary>
	/// COMを初期化し、ウィンドウを生成し表示する
	/// </summary>
	/// <param name="title">タイトルバーの文字</param>
	void Initialize(const wchar_t* title);

	/// <summary>
	/// OSのメッセージを1件処理する。終了メッセージを受け取った場合はtrueを返す
	/// </summary>
	/// <returns>終了メッセージを受け取った場合はtrue、継続する場合はfalse</returns>
	bool ProcessMessage();

	/// <summary>
	/// ウィンドウの破棄、ウィンドウクラスの登録解除、COMの終了処理を行う
	/// </summary>
	void Finalize();

	// ゲーム画面の解像度（ゲームの座標の基準。起動したときのクライアント領域の大きさでもある）
	static constexpr int32_t kClientWidth = 1280;
	static constexpr int32_t kClientHeight = 720;

	// 枠をドラッグして小さくできる、クライアント領域の最小の大きさ
	static constexpr int32_t kMinClientWidth = 320;
	static constexpr int32_t kMinClientHeight = 180;

	/// <summary>
	/// クライアント領域の中で、ゲーム画面を表示する矩形（縦横比を保って一番大きく。中央に寄せる）
	/// </summary>
	[[nodiscard]] static GameScreenRect FitGameScreen(float clientWidth, float clientHeight);

	/// <summary>
	/// 今のクライアント領域の大きさ（最小化中は 0 になることがある）
	/// </summary>
	void GetClientSize(uint32_t& width, uint32_t& height) const;

	/// <summary>
	/// ウィンドウの大きさが変わっていれば、新しいクライアント領域の大きさを返す（読むと消える。最小化中は返さない）
	/// </summary>
	/// <returns>変わっていた場合は true</returns>
	bool ConsumeResize(uint32_t& width, uint32_t& height);

	/// <summary>
	/// 枠なしの全画面と、元のウィンドウを切り替える（F11 / Alt+Enter）
	/// </summary>
	void ToggleFullscreen();

	/// <summary>
	/// 枠なしの全画面か
	/// </summary>
	[[nodiscard]] bool IsFullscreen() const { return fullscreen_; }

	/// <summary>
	/// 今のウィンドウの位置・大きさ（全画面のときは、全画面にする前のもの）
	/// </summary>
	[[nodiscard]] WindowState GetWindowState() const;

	/// <summary>
	/// ウィンドウの位置・大きさを戻す（画面の外に出るときは、Windows が見える位置に直す）
	/// </summary>
	void ApplyWindowState(const WindowState& state);

	/// <summary>
	/// ウィンドウハンドルを取得する
	/// </summary>
	/// <returns>ウィンドウハンドル</returns>
	const HWND& GetHwnd() const { return hwnd_; }

	/// <summary>
	/// インスタンスハンドルを取得する
	/// </summary>
	/// <returns>インスタンスハンドル</returns>
	HINSTANCE GetHInstance() const { return hInstance_; }

private:

	// ウィンドウクラス名（登録と登録解除で同じ名前を使う）
	static constexpr const wchar_t* kWindowClassName = L"CG2WindowClass";

	// このウィンドウへのメッセージの処理（WindowProc から呼ぶ）
	LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam, bool& handled);

	HWND hwnd_ = nullptr;
	HINSTANCE hInstance_ = nullptr;

	// 大きさの変更（WM_SIZE で覚え、Framework が描画の合間に読む）
	bool resizePending_ = false;
	uint32_t pendingWidth_ = 0;
	uint32_t pendingHeight_ = 0;

	// 枠なしの全画面
	bool fullscreen_ = false;
	LONG_PTR windowedStyle_ = 0;      // 全画面にする前のウィンドウの種類（枠・タイトルバーなど）
	WINDOWPLACEMENT windowedPlacement_{}; // 全画面にする前の位置と大きさ（最大化していたかも）
};

} // namespace Engine
