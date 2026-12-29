#pragma once
#include <Windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdint>
#include <memory>
#include <chrono>

#include "D3D12Device.h"
#include "CommandContext.h"
#include "SwapChain.h"
#include "FrameSync.h"
#include "FrameContext.h"
#include "UniqueResource.h"
#include "Graphics/ConstantBufferAllocator.h"

namespace Engine {

/// <summary>
/// DirectX12のデバイス・コマンド・スワップチェーンなど描画基盤全般を統括するファサードクラス。
/// 実体はD3D12Device / CommandContext / SwapChain / FrameSyncの各クラスに委譲する。
/// </summary>
class DirectXCommon {
public:
    DirectXCommon() = default;
    ~DirectXCommon() = default;

    //コピー禁止
    DirectXCommon(const DirectXCommon&) = delete;
    DirectXCommon& operator=(const DirectXCommon&) = delete;

    /// <summary>
    /// デバイス・コマンド・スワップチェーンなど描画に必要な各種リソースを初期化する
    /// </summary>
    /// <param name="hwnd">対象のウィンドウハンドル</param>
    /// <param name="width">画面の幅</param>
    /// <param name="height">画面の高さ</param>
    void Initialize(HWND hwnd, uint32_t width, uint32_t height);

    /// <summary>
    /// 今フレームが使うスロットのGPU処理（kFrameCount個前のフレーム）が終わるまで待ち、CPUが書くリソースを触れる状態にする。
    /// 1フレームの最初（Update前）に1度呼ぶ。frameIndexとConstantBufferAllocatorもここで切り替わる
    /// </summary>
    void WaitForFrameSlot();

    /// <summary>
    /// GPUの処理がすべて完了するまで待つ。GPUが使用中の可能性があるリソースを解放する前（シーン切り替え・終了時）に呼ぶ
    /// </summary>
    void WaitIdle();

    /// <summary>
    /// 画面（バックバッファと深度）の大きさを、ウィンドウのクライアント領域に合わせて作り直す（描画の合間に呼ぶ。中で GPU を待つ）。
    /// ゲームを描く範囲（ビューポート）は、縦横比を保って、その中に収める（余りは黒い帯）
    /// </summary>
    /// <param name="width">クライアント領域の幅</param>
    /// <param name="height">クライアント領域の高さ</param>
    void Resize(uint32_t width, uint32_t height);

    /// <summary>
    /// 画面（バックバッファ）の大きさ
    /// </summary>
    [[nodiscard]] uint32_t GetBackBufferWidth() const { return backBufferWidth_; }
    [[nodiscard]] uint32_t GetBackBufferHeight() const { return backBufferHeight_; }

    /// <summary>
    /// 1フレームの描画開始処理（バリア設定・レンダーターゲットのクリアなど）を行う
    /// </summary>
    void BeginFrame();

    /// <summary>
    /// 描画先をバックバッファ（と深度）に戻す（オフスクリーンのテクスチャに描いた後、ImGui などを画面に描く前に呼ぶ）
    /// </summary>
    void BindBackBuffer();

    /// <summary>
    /// MSAA（ふちのギザギザを減らす）で描いたシーンを、バックバッファへ写す。シーンを描き終えて、ImGui を描く前に呼ぶ
    /// （エディタで、シーンをビューポートのテクスチャに描いているときは呼ばない）。写した後は、バックバッファを描画先にする
    /// </summary>
    void ResolveSceneToBackBuffer();

    /// <summary>
    /// シーンを描くときの MSAA の数（1 なら、MSAA なし）。パイプラインの数と合わせる
    /// </summary>
    [[nodiscard]] uint32_t GetSampleCount() const { return sampleCount_; }

    /// <summary>
    /// 今シーンを描いている範囲の高さ（ピクセル）を決める（エディタのビューポートに描くとき。輪郭線の太さなど、ピクセルで決めるものに使う）
    /// </summary>
    void SetSceneHeight(float height) { frameContext_->sceneHeight = height; }

    /// <summary>
    /// 使いたい MSAA の数（GPU が対応していなければ、下げる）
    /// </summary>
    static constexpr uint32_t kDesiredSampleCount = 4;

    /// <summary>
    /// 1フレームの描画終了処理（コマンド実行・画面表示・FPS調整）を行う。GPUの完了は待たない（次にそのスロットを使う時に待つ）
    /// </summary>
    void EndFrame();

    /// <summary>
    /// 終了処理を行う
    /// </summary>
    void Finalize();

    /// <summary>
    /// 記録済みコマンドをGPUへ投入し、完了を待つ（初期化時など）
    /// </summary>
    void FlushCommands();

    /// <summary>
    /// フレーム外（描画開始前）でアップロード等のコマンドを記録するため、コマンドリストを開く。
    /// WaitIdle() の後に呼び、記録後は FlushCommands() で投入して完了を待つ
    /// </summary>
    void BeginUpload();

    /// <summary>
    /// コマンドリストが開いていて、コマンドを記録できる状態か（初期化中・BeginUpload 後・BeginFrame〜EndFrame の間）
    /// </summary>
    [[nodiscard]] bool IsRecording() const { return recording_; }

    /// <summary>
    /// D3D12デバイスを取得する
    /// </summary>
    /// <returns>D3D12デバイス</returns>
    ID3D12Device* GetDevice() const { return device_->Get(); }

    /// <summary>
    /// コマンドリストを取得する
    /// </summary>
    /// <returns>コマンドリスト</returns>
    ID3D12GraphicsCommandList* GetCommandList() const { return commandContext_->GetCommandList(); }

    /// <summary>
    /// コマンドキューを取得する
    /// </summary>
    /// <returns>コマンドキュー</returns>
    ID3D12CommandQueue* GetCommandQueue() const { return commandContext_->GetCommandQueue(); }

    /// <summary>
    /// RTVディスクリプタ1個分のサイズを取得する
    /// </summary>
    /// <returns>RTVディスクリプタ1個分のサイズ</returns>
    uint32_t GetDescriptorSizeRTV() const { return descriptorSizeRTV_; }

    /// <summary>
    /// DSVディスクリプタ1個分のサイズを取得する
    /// </summary>
    /// <returns>DSVディスクリプタ1個分のサイズ</returns>
    uint32_t GetDescriptorSizeDSV() const { return descriptorSizeDSV_; }

    /// <summary>
    /// 「今フレームで使うべきコマンドリスト」を保持する共有オブジェクトを取得する。
    /// 中身はBeginFrame()のたびに最新の状態へ更新される。
    /// </summary>
    /// <returns>FrameContextの共有ポインタ</returns>
    std::shared_ptr<const FrameContext> GetFrameContext() const { return frameContext_; }

private:
    /// <summary>
    /// 深度ステンシルリソース・DSVヒープを生成する（SRVヒープは SrvManager が持つ）
    /// </summary>
    /// <param name="width">深度ステンシルテクスチャの幅</param>
    /// <param name="height">深度ステンシルテクスチャの高さ</param>
    void InitializeHeapsAndDepthStencil(uint32_t width, uint32_t height);

    // 深度ステンシルのリソースと DSV を作る（作ったときと、大きさを変えたとき）
    void CreateDepthStencil(uint32_t width, uint32_t height);
    // MSAA の描画先（色）と、写すときの作業用のテクスチャを作る（MSAA を使うときだけ）
    void CreateMultisampleTarget(uint32_t width, uint32_t height);
    // シーンの描画先（MSAA を使うなら MSAA のもの、使わないならバックバッファ）と深度を、描画先にする
    void BindSceneTarget();

    // ゲームを描く範囲（ビューポート / シザー）を、画面の大きさから決める
    void UpdateViewport();

    //FPS固定初期化
    void InitializeFixFPS();

    //FPS固定更新
    void UpdateFixFPS();

    //記録時間(FPS固定用)
    std::chrono::steady_clock::time_point reference_;

    //待機用の高精度タイマー（FPS固定用）
    UniqueHandle limiterTimer_;

    //フレームスロットごとの、GPU完了を示すフェンス値
    uint64_t frameFenceValues_[kFrameCount] = {};
    uint32_t frameIndex_ = 0;
    bool recording_ = true; // コマンドリストが開いているか（作った直後は開いている）

private:
    std::unique_ptr<D3D12Device> device_;
    std::unique_ptr<CommandContext> commandContext_;
    std::unique_ptr<SwapChain> swapChain_;
    std::unique_ptr<FrameSync> frameSync_;
    std::shared_ptr<FrameContext> frameContext_;
    std::unique_ptr<ConstantBufferAllocator> constantBufferAllocator_;

    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap_;
    Microsoft::WRL::ComPtr<ID3D12Resource> depthStencilResource_;
    uint32_t sampleCount_ = 1; // シーンを描くときの MSAA の数
    Microsoft::WRL::ComPtr<ID3D12Resource> msaaColor_;     // MSAA で描く色（sampleCount_ > 1 のときだけ）
    Microsoft::WRL::ComPtr<ID3D12Resource> resolvedColor_; // MSAA を 1 枚にまとめたもの（バックバッファへ写す前の作業用）
    Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> msaaRtvHeap_;

    uint32_t descriptorSizeRTV_ = 0;
    uint32_t descriptorSizeDSV_ = 0;

    D3D12_VIEWPORT viewport_{};
    D3D12_RECT scissorRect_{};
    uint32_t backBufferWidth_ = 0;
    uint32_t backBufferHeight_ = 0;
};

} // namespace Engine
