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
    TextureManager() = default;
    ~TextureManager() = default;

    // コピー禁止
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
    /// <param name="forceSrgb">true なら、ファイルに sRGB の印がなくても、sRGB の色として読む（glTF の色のテクスチャ用）</param>
    /// <returns>読み込んだテクスチャのハンドル</returns>
    TextureHandle LoadTexture(const std::string& filePath, bool forceSrgb = false);

    /// <summary>
    /// メモリ上の画像（PNG・JPEG などのファイルの中身）を読み込み、GPUへ転送してSRVを作成する。
    /// glTF（.glb / .vrm）の中に入っている画像に使う（必ず sRGB の色として読む）。同じ名前は読み込み直さずに、それを返す。
    /// 読み込みに失敗した場合はログを出し、白テクスチャを返す
    /// </summary>
    /// <param name="name">テクスチャの名前（"Resource/a.vrm#image0" など。ファイルのパスと重ならないもの）</param>
    /// <param name="data">画像のバイト列</param>
    /// <param name="size">バイト数</param>
    /// <returns>読み込んだテクスチャのハンドル</returns>
    TextureHandle LoadTextureFromMemory(const std::string& name, const void* data, size_t size);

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

    /// <summary>
    /// 読み込み済みか
    /// </summary>
    [[nodiscard]] bool IsLoaded(const std::string& filePath) const;

    /// <summary>
    /// まだテクスチャを読み込めるか（SRV の空きがあるか）
    /// </summary>
    [[nodiscard]] bool CanLoadMore() const;

    /// <summary>
    /// 読み込み済みのテクスチャを、ファイルから読み直す（ホットリロード）。
    /// SRV の番号はそのままなので、このテクスチャを使っているもの（スプライト・モデル）は、そのまま新しい画像になる。
    /// GPU の処理が終わるのを待つので、フレームの外（描画を始める前）で呼ぶ
    /// </summary>
    /// <returns>読み直せた場合は true（読み込めなかった場合は、前の画像のまま）</returns>
    bool ReloadTexture(const std::string& filePath);

private:
    // テクスチャ1枚分のデータ
    struct TextureData {
        DirectX::TexMetadata metadata{};
        Microsoft::WRL::ComPtr<ID3D12Resource> resource;
        uint32_t srvIndex = 0;
        D3D12_CPU_DESCRIPTOR_HANDLE srvHandleCPU{};
        D3D12_GPU_DESCRIPTOR_HANDLE srvHandleGPU{};
        bool isFallback = false; // 読み込めずに、白テクスチャで代わりにしている（SRV は白テクスチャのもの）
    };

    // 画像ファイルを読み、ミップマップを作る（失敗したら false）
    [[nodiscard]] static bool LoadImageFile(const std::string& filePath, DirectX::ScratchImage& outImage, bool forceSrgb);

    // 画像を sRGB の形式にする（sRGB の形式がないものは、そのまま）
    static void ForceSrgb(DirectX::ScratchImage& image);

    // メモリ上の画像を読み、ミップマップを作る（失敗したら false）
    [[nodiscard]] static bool LoadImageMemory(const void* data, size_t size, DirectX::ScratchImage& outImage);

    // ミップマップを作る（作れなければ、そのまま使う）
    static void GenerateMips(DirectX::ScratchImage& image, DirectX::ScratchImage& outImage);

    // 読み込んだ画像を key の名前で登録して、GPU へ転送する（読み込めなかった場合は、白テクスチャとして登録する）
    TextureHandle RegisterImage(const std::string& key, const std::string& displayName, bool loaded, const DirectX::ScratchImage& image);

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
