#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <d3d12.h>
#include <wrl/client.h>

#include "External/DirectXTex/DirectXTex.h"

namespace Engine {

class DirectXCommon;
class SrvManager;

/// <summary>
/// 読み込み済みテクスチャを描画で使うための情報（値として気軽にコピーしてよい）。
/// テクスチャ本体は TextureManager が終了まで持ち続けるので、これ自体は所有権を持たない
/// </summary>
struct TextureHandle {
    uint32_t srvIndex = 0;                  // SRVマネージャ内の番号
    D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle{}; // SRV の GPU ハンドル（描画で使う）
    uint32_t width = 0;                      // テクスチャの幅（ピクセル）
    uint32_t height = 0;                     // テクスチャの高さ（ピクセル）

    /// <summary>
    /// テクスチャが設定されているか
    /// </summary>
    [[nodiscard]] bool IsValid() const { return gpuHandle.ptr != 0; }
};

/// <summary>
/// テクスチャファイルの読み込みと、GPUへの転送を行うクラス。
/// 読み込んだテクスチャはファイルパスをキーに保持し、同じファイルは1枚を共有する（終了まで解放しない）。
/// SRVの番号は SrvManager から確保する。デフォルトテクスチャ（白）も提供する
/// </summary>
class TextureManager {
public:
    /// <summary>
    /// シングルトンインスタンスを取得する
    /// </summary>
    /// <returns>TextureManagerのインスタンス</returns>
    [[nodiscard]] static TextureManager* GetInstance();

    // コピー禁止（インスタンスは GetInstance() の1つだけ）
    TextureManager(const TextureManager&) = delete;
    TextureManager& operator=(const TextureManager&) = delete;

    /// <summary>
    /// 初期化する（SrvManagerの初期化後に呼ぶ）
    /// </summary>
    /// <param name="dxCommon">デバイス・コマンドリストの取得元</param>
    /// <param name="srvManager">SRVの番号の確保に使うSRVマネージャ</param>
    void Initialize(DirectXCommon* dxCommon, SrvManager* srvManager);

    /// <summary>
    /// 保持しているテクスチャをすべて解放する。デバイス解放前に呼ぶ
    /// </summary>
    void Finalize();

    /// <summary>
    /// テクスチャファイルを読み込み、GPUへ転送してSRVを作成する（ミップマップも生成する）。
    /// 読み込み済みのファイルなら、読み込み直さずにそれを返す。
    /// 読み込みに失敗した場合はログを出し、白テクスチャを返す（以降、同じパスは白として扱う）。
    /// コマンドリストが開いている間（初期化中・シーンの読み込み中）に呼ぶこと
    /// </summary>
    /// <param name="filePath">読み込むテクスチャファイルのパス（UTF-8）</param>
    /// <returns>読み込んだテクスチャのハンドル</returns>
    TextureHandle LoadTexture(const std::string& filePath);

    /// <summary>
    /// デフォルトテクスチャ（1x1の白）を作成する。Framework初期化時に1度だけ呼ぶ
    /// </summary>
    void CreateDefaultTextures();

    /// <summary>
    /// 白い1x1のテクスチャを取得する（テクスチャなしで色だけで描画したいときに使う）
    /// </summary>
    [[nodiscard]] const TextureHandle& GetWhiteTexture() const { return whiteHandle_; }

    /// <summary>
    /// アップロード用の中間バッファを解放する。
    /// GPUへの転送コマンドが完了した後（FlushCommands の後）に呼ぶこと
    /// </summary>
    void ReleaseUploadBuffers();

    /// <summary>
    /// 読み込み済みテクスチャのハンドルを取得する
    /// </summary>
    /// <param name="filePath">LoadTexture で読み込んだファイルのパス</param>
    [[nodiscard]] TextureHandle GetTextureHandle(const std::string& filePath) const;

    /// <summary>
    /// メタデータ（幅・高さ・フォーマット・ミップ段数）を取得する
    /// </summary>
    /// <param name="filePath">LoadTexture で読み込んだファイルのパス</param>
    [[nodiscard]] const DirectX::TexMetadata& GetMetaData(const std::string& filePath) const;

    /// <summary>
    /// SRVインデックスを取得する
    /// </summary>
    /// <param name="filePath">LoadTexture で読み込んだファイルのパス</param>
    [[nodiscard]] uint32_t GetSrvIndex(const std::string& filePath) const;

    /// <summary>
    /// SRVのGPUハンドルを取得する
    /// </summary>
    /// <param name="filePath">LoadTexture で読み込んだファイルのパス</param>
    [[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE GetSrvHandleGPU(const std::string& filePath) const;

private:
    TextureManager() = default;
    ~TextureManager() = default;

    // テクスチャ1枚分のデータ
    struct TextureData {
        DirectX::TexMetadata metadata{};
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        uint32_t srvIndex = 0;
        D3D12_CPU_DESCRIPTOR_HANDLE srvHandleCPU{};
        D3D12_GPU_DESCRIPTOR_HANDLE srvHandleGPU{};
    };

    // 画像データからテクスチャリソースを作ってアップロードし、SRVを作成して textureData に書き込む
    void CreateTextureData(TextureData& textureData, const DirectX::ScratchImage& image);

    // 読み込み済みテクスチャのデータを取得する（読み込んでいなければ停止する）
    [[nodiscard]] const TextureData& FindTextureData(const std::string& filePath) const;

    // ファイルパスから、テクスチャデータのキーを作る（表記ゆれ・大文字小文字をそろえる。ModelManagerと共通）
    [[nodiscard]] static std::string MakeKey(const std::string& filePath);

    // テクスチャデータから、描画用のハンドルを作る
    [[nodiscard]] static TextureHandle MakeHandle(const TextureData& textureData);

private:
    DirectXCommon* dxCommon_ = nullptr;
    SrvManager* srvManager_ = nullptr;

    // テクスチャデータ（キー: そろえたファイルパス）
    std::unordered_map<std::string, TextureData> textureDatas_;
    // 白テクスチャ（ファイルから読まないので、textureDatas_ とは別に持つ）
    TextureData whiteTexture_;
    TextureHandle whiteHandle_;

    // GPUへの転送が終わるまで生かしておく、アップロード用の中間バッファ
    std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> pendingUploadBuffers_;
};

} // namespace Engine
