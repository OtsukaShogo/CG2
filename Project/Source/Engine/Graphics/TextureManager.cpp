#include "TextureManager.h"
#include "AssetPath.h"
#include "SrvManager.h"
#include "Core/D3D12Util.h"
#include "Core/ConvertString.h"
#include "Core/DebugUtil.h"
#include "Core/DirectXCommon.h"
#include <cassert>
#include <cstring>

namespace Engine {

void TextureManager::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager) {
    assert(dxCommon != nullptr && srvManager != nullptr);
    dxCommon_ = dxCommon;
    srvManager_ = srvManager;
    textureDatas_.clear();
    pendingUploadBuffers_.clear();
    whiteTexture_ = {};
    whiteHandle_ = {};
}

void TextureManager::Finalize() {
    // SRVの番号は返却しない（このあと SrvManager ごとヒープを破棄するため）
    textureDatas_.clear();
    pendingUploadBuffers_.clear();
    whiteTexture_ = {};
    whiteHandle_ = {};
}

void TextureManager::ReleaseUploadBuffers() {
    pendingUploadBuffers_.clear();
}

std::string TextureManager::MakeKey(const std::string& filePath) {
    return ConvertString(MakeAssetKey(filePath));
}

TextureHandle TextureManager::MakeHandle(const TextureData& textureData) {
    TextureHandle handle;
    handle.srvIndex = textureData.srvIndex;
    handle.gpuHandle = textureData.srvHandleGPU;
    handle.width = static_cast<uint32_t>(textureData.metadata.width);
    handle.height = static_cast<uint32_t>(textureData.metadata.height);
    return handle;
}

void TextureManager::CreateTextureData(TextureData& textureData, const DirectX::ScratchImage& image) {
    ID3D12Device* device = dxCommon_->GetDevice();
    ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();

    textureData.metadata = image.GetMetadata();

    // テクスチャリソース作成
    textureData.resource = CreateTextureResource(device, textureData.metadata);

    // アップロード（中間バッファは、GPUの転送完了後に ReleaseUploadBuffers で解放する）
    pendingUploadBuffers_.push_back(UploadTextureData(textureData.resource.Get(), image, device, commandList));

    // SRV確保
    textureData.srvIndex = srvManager_->Allocate();
    textureData.srvHandleCPU = srvManager_->GetCPUDescriptorHandle(textureData.srvIndex);
    textureData.srvHandleGPU = srvManager_->GetGPUDescriptorHandle(textureData.srvIndex);

    // SRV作成
    srvManager_->CreateSRVforTexture2D(
        textureData.srvIndex, textureData.resource.Get(),
        textureData.metadata.format, static_cast<UINT>(textureData.metadata.mipLevels));
}

void TextureManager::CreateDefaultTextures() {
    DirectX::ScratchImage white{};
    HRESULT hr = white.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 1, 1, 1, 1);
    assert(SUCCEEDED(hr));
    std::memset(white.GetPixels(), 0xFF, white.GetPixelsSize());

    // テクスチャ枚数上限チェック
    assert(srvManager_->CanAllocate());
    CreateTextureData(whiteTexture_, white);
    whiteHandle_ = MakeHandle(whiteTexture_);
}

void TextureManager::ForceSrgb(DirectX::ScratchImage& image) {
    // 色の画像として、sRGB で読む（読み込みでは WIC_FLAGS_FORCE_SRGB が効かず、sRGB の印がない PNG は、リニアとして読まれるため）
    const DXGI_FORMAT format = image.GetMetadata().format;
    const DXGI_FORMAT srgb = DirectX::MakeSRGB(format);
    if (srgb != format) {
        image.OverrideFormat(srgb);
    }
}

bool TextureManager::LoadImageFile(const std::string& filePath, DirectX::ScratchImage& outImage, bool forceSrgb) {
    // 画像読み込み（UTF-8 のパスをワイド文字へ変換して、日本語パスにも対応する）
    const std::wstring pathW = ConvertString(filePath);
    DirectX::ScratchImage image{};
    HRESULT hr = DirectX::LoadFromWICFile(pathW.c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
    if (FAILED(hr)) {
        return false;
    }
    if (forceSrgb) {
        ForceSrgb(image);
    }
    GenerateMips(image, outImage);
    return true;
}

bool TextureManager::LoadImageMemory(const void* data, size_t size, DirectX::ScratchImage& outImage) {
    if (data == nullptr || size == 0) {
        return false;
    }
    DirectX::ScratchImage image{};
    HRESULT hr = DirectX::LoadFromWICMemory(data, size, DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
    if (FAILED(hr)) {
        return false;
    }
    ForceSrgb(image); // glTF の色のテクスチャは、必ず sRGB
    GenerateMips(image, outImage);
    return true;
}

void TextureManager::GenerateMips(DirectX::ScratchImage& image, DirectX::ScratchImage& outImage) {
    // ミップマップ生成（失敗した場合はミップなしのまま使う）
    DirectX::ScratchImage mipImages{};
    HRESULT hr = DirectX::GenerateMipMaps(
        image.GetImages(), image.GetImageCount(), image.GetMetadata(),
        DirectX::TEX_FILTER_SRGB, 0, mipImages);
    outImage = SUCCEEDED(hr) ? std::move(mipImages) : std::move(image);
}

TextureHandle TextureManager::LoadTexture(const std::string& filePath, bool forceSrgb) {
    const std::string key = MakeKey(filePath);

    // 読み込み済みテクスチャを検索
    if (textureDatas_.contains(key)) {
        return MakeHandle(textureDatas_.at(key));
    }

    // テクスチャ枚数上限チェック
    assert(srvManager_->CanAllocate());

    DirectX::ScratchImage image{};
    const bool loaded = LoadImageFile(filePath, image, forceSrgb);
    return RegisterImage(key, filePath, loaded, image);
}

TextureHandle TextureManager::LoadTextureFromMemory(const std::string& name, const void* data, size_t size) {
    const std::string key = MakeKey(name);
    if (textureDatas_.contains(key)) {
        return MakeHandle(textureDatas_.at(key));
    }
    assert(srvManager_->CanAllocate());

    DirectX::ScratchImage image{};
    const bool loaded = LoadImageMemory(data, size, image);
    return RegisterImage(key, name, loaded, image);
}

TextureHandle TextureManager::RegisterImage(const std::string& key, const std::string& displayName, bool loaded, const DirectX::ScratchImage& image) {
    if (!loaded) {
        DebugUtil::Log("[TextureManager] テクスチャの読み込みに失敗しました: " + displayName + "\n");
        // 同じ名前を何度も読み直さないよう、白テクスチャとして登録しておく
        TextureData fallback = whiteTexture_;
        fallback.isFallback = true;
        textureDatas_[key] = fallback;
        return whiteHandle_;
    }

    // コマンドリストが閉じている（フレームの途中で、エディタなどから読み込んだ）ときは、その場でアップロードして、完了を待つ
    const bool immediate = !dxCommon_->IsRecording();
    if (immediate) {
        dxCommon_->BeginUpload();
    }

    // テクスチャデータを追加して書き込む
    TextureData& textureData = textureDatas_[key];
    CreateTextureData(textureData, image);

    if (immediate) {
        dxCommon_->FlushCommands();
        ReleaseUploadBuffers(); // 完了を待ったので、アップロード用のバッファを解放できる
    }
    return MakeHandle(textureData);
}

bool TextureManager::IsLoaded(const std::string& filePath) const {
    return textureDatas_.contains(MakeKey(filePath));
}

bool TextureManager::CanLoadMore() const {
    return srvManager_->CanAllocate();
}

bool TextureManager::ReloadTexture(const std::string& filePath) {
    const std::string key = MakeKey(filePath);
    auto found = textureDatas_.find(key);
    if (found == textureDatas_.end()) {
        return false;
    }
    DirectX::ScratchImage image{};
    if (!LoadImageFile(filePath, image, false)) {
        DebugUtil::Log("[TextureManager] テクスチャを読み直せませんでした（前の画像のまま）: " + filePath + "\n");
        return false;
    }

    // 古いリソースを GPU が使い終わるのを待ってから、差し替える
    dxCommon_->WaitIdle();
    const bool immediate = !dxCommon_->IsRecording();
    if (immediate) {
        dxCommon_->BeginUpload();
    }

    TextureData& textureData = found->second;
    if (textureData.isFallback) {
        // 前は読み込めずに白テクスチャを使っていた: 新しく SRV を確保する（白テクスチャの SRV は書き換えない）
        if (!srvManager_->CanAllocate()) {
            if (immediate) {
                dxCommon_->FlushCommands();
            }
            return false;
        }
        textureData = TextureData{};
        CreateTextureData(textureData, image);
    } else {
        // 同じ SRV の番号に、新しいリソースのビューを作り直す（この番号を使っている描画は、そのまま新しい画像になる）
        ID3D12Device* device = dxCommon_->GetDevice();
        textureData.metadata = image.GetMetadata();
        textureData.resource = CreateTextureResource(device, textureData.metadata);
        pendingUploadBuffers_.push_back(UploadTextureData(textureData.resource.Get(), image, device, dxCommon_->GetCommandList()));
        srvManager_->CreateSRVforTexture2D(
            textureData.srvIndex, textureData.resource.Get(),
            textureData.metadata.format, static_cast<UINT>(textureData.metadata.mipLevels));
    }

    if (immediate) {
        dxCommon_->FlushCommands();
        ReleaseUploadBuffers();
    }
    DebugUtil::Log("[TextureManager] テクスチャを読み直しました: " + filePath + "\n");
    return true;
}

const TextureManager::TextureData& TextureManager::FindTextureData(const std::string& filePath) const {
    const std::string key = MakeKey(filePath);
    assert(textureDatas_.contains(key) && "LoadTexture で読み込んでいないテクスチャです");
    return textureDatas_.at(key);
}

TextureHandle TextureManager::GetTextureHandle(const std::string& filePath) const {
    return MakeHandle(FindTextureData(filePath));
}

const DirectX::TexMetadata& TextureManager::GetMetaData(const std::string& filePath) const {
    return FindTextureData(filePath).metadata;
}

uint32_t TextureManager::GetSrvIndex(const std::string& filePath) const {
    return FindTextureData(filePath).srvIndex;
}

D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::GetSrvHandleGPU(const std::string& filePath) const {
    return FindTextureData(filePath).srvHandleGPU;
}

} // namespace Engine
