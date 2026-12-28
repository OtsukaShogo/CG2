#pragma once
#include <Windows.h>
#include <d3d12.h>
#include <cstdint>
#include <memory>
#include <unordered_map>

// ImGui を使う箇所では、このヘッダをインクルードする（USE_IMGUI のときだけ、ImGui の各ヘッダがまとめて入る）
#ifdef USE_IMGUI
#include "imgui.h"
#include "imgui_impl_dx12.h"
#include "imgui_impl_win32.h"
#include "ImGuizmo.h"
#endif

namespace Engine {

class WinApp;
class DirectXCommon;
class SrvManager;

/// <summary>
/// ImGuiの初期化・フレーム制御・終了処理をまとめて扱うクラス。
/// USE_IMGUI が定義されていないビルド（Release）では、どの関数も何もしない（呼び出し側に #ifdef は不要）
/// </summary>
class ImGuiManager {
public:
    ImGuiManager() = default;
    ~ImGuiManager() = default;

    //コピー禁止
    ImGuiManager(const ImGuiManager&) = delete;
    ImGuiManager& operator=(const ImGuiManager&) = delete;

    /// <summary>
    /// ImGuiを初期化する
    /// </summary>
    /// <param name="winApp">ウィンドウハンドルの取得元</param>
    /// <param name="dxCommon">デバイス・コマンドキュー・コマンドリストの取得元</param>
    /// <param name="srvManager">ImGuiが使うSRVの番号の確保元（フォントテクスチャなど）</param>
    void Initialize(WinApp* winApp, DirectXCommon* dxCommon, SrvManager* srvManager);

    /// <summary>
    /// ImGuiの受付開始（毎フレーム、ImGuiのウィンドウを作る処理より前に呼ぶ）
    /// </summary>
    void Begin();

    /// <summary>
    /// ImGuiの受付終了（このフレームのウィンドウの内容を確定する。ImGuiのウィンドウを作る処理の後に呼ぶ）
    /// </summary>
    void End();

    /// <summary>
    /// ImGuiを画面に描画する（End の後、描画処理の中で呼ぶ）
    /// </summary>
    void Draw();

    /// <summary>
    /// ImGuiの終了処理を行う
    /// </summary>
    void Finalize();

    /// <summary>
    /// ImGuiがキーボード入力（テキスト入力欄など）を使いたがっているかを返す
    /// </summary>
    [[nodiscard]] bool WantCaptureKeyboard() const;

    /// <summary>
    /// ImGuiがマウス入力（ウィンドウ上のカーソルやドラッグ）を使いたがっているかを返す
    /// </summary>
    [[nodiscard]] bool WantCaptureMouse() const;

    /// <summary>
    /// ウィンドウメッセージをImGuiに渡す（WinAppのウィンドウプロシージャから、毎回最初に呼ぶ）
    /// </summary>
    /// <returns>ImGuiがメッセージを処理した場合は true（ゲーム側には渡さない）</returns>
    [[nodiscard]] static bool WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

private:
    bool initialized_ = false;
    DirectXCommon* dxCommon_ = nullptr;
    SrvManager* srvManager_ = nullptr;
    // ImGuiに貸し出しているSRVの番号（キー: CPUディスクリプタハンドルのptr）
    std::unordered_map<size_t, uint32_t> srvIndices_;
};

#ifdef USE_IMGUI
/// <summary>
/// エディタの配色に合わせた ImGui の部品（USE_IMGUI のビルドだけ）
/// </summary>
namespace ImGuiEx {

/// <summary>
/// 整数の入力欄（ImGui::InputInt と同じ使い方）。- / + のボタンを、エディタのアクセントカラーで表示する
/// </summary>
/// <param name="label">ラベル（"##" から後ろは表示しない）</param>
/// <param name="value">編集する値</param>
/// <param name="step">- / + で変わる量</param>
/// <returns>値が変わったら true</returns>
bool InputInt(const char* label, int* value, int step = 1);

} // namespace ImGuiEx
#endif

} // namespace Engine
