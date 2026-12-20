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

TextureManager* TextureManager::GetInstance() {
    static TextureManager instance;
    return &instance;
}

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

TextureHandle TextureManager::LoadTexture(const std::string& filePath) {
    const std::string key = MakeKey(filePath);

    // 読み込み済みテクスチャを検索
    if (textureDatas_.contains(key)) {
        return MakeHandle(textureDatas_.at(key));
    }

    // テクスチャ枚数上限チェック
    assert(srvManager_->CanAllocate());

    // 画像読み込み（UTF-8 のパスをワイド文字へ変換して、日本語パスにも対応する）
    const std::wstring pathW = ConvertString(filePath);
    DirectX::ScratchImage image{};
    HRESULT hr = DirectX::LoadFromWICFile(pathW.c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
    if (FAILED(hr)) {
        DebugUtil::Log("[TextureManager] テクスチャの読み込みに失敗しました: " + filePath + "\n");
        // 同じパスを何度も読み直さないよう、白テクスチャとして登録しておく
        textureDatas_[key] = whiteTexture_;
        return whiteHandle_;
    }

    // ミップマップ生成（失敗した場合はミップなしのまま使う）
    DirectX::ScratchImage mipImages{};
    hr = DirectX::GenerateMipMaps(
        image.GetImages(), image.GetImageCount(), image.GetMetadata(),
        DirectX::TEX_FILTER_SRGB, 0, mipImages);
    const DirectX::ScratchImage& source = SUCCEEDED(hr) ? mipImages : image;

    // テクスチャデータを追加して書き込む
    TextureData& textureData = textureDatas_[key];
    CreateTextureData(textureData, source);

    return MakeHandle(textureData);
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
