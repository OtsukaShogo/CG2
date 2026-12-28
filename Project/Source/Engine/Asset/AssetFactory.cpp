#include "AssetFactory.h"
#include "Core/DirectXCommon.h"
#include "Asset/GltfLoader.h"
#include <cassert>
#include <cctype>

namespace Engine {

void AssetFactory::Initialize(DirectXCommon* dx, TextureManager* textureManager) {
    assert(textureManager != nullptr);
    device_ = dx->GetDevice();
    textureManager_ = textureManager;
}

std::shared_ptr<Model> AssetFactory::CreateModel(const std::string& directoryPath, const std::string& filename) {
    // 拡張子で、読み方を選ぶ（.gltf / .glb / .vrm は glTF、それ以外は OBJ）
    std::string extension;
    const size_t dot = filename.find_last_of('.');
    if (dot != std::string::npos) {
        extension = filename.substr(dot);
        for (char& c : extension) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    if (IsGltfExtension(extension)) {
        const std::string filePath = directoryPath.empty() ? filename : directoryPath + "/" + filename;
        return Model::CreateFromGltf(filePath, device_, textureManager_);
    }
    return Model::CreateFromObj(directoryPath, filename, device_, textureManager_);
}

std::shared_ptr<Model> AssetFactory::CreatePrimitiveModel(PrimitiveType type) {
    return Model::CreatePrimitive(type, device_, textureManager_);
}

std::unique_ptr<Object3d> AssetFactory::CreateObject3d(std::shared_ptr<const Model> model) {
    assert(object3dCommon_ != nullptr);
    return Object3d::Create(std::move(model), object3dCommon_);
}

std::unique_ptr<Sprite> AssetFactory::CreateSprite(float width, float height) {
    assert(spriteCommon_ != nullptr);
    return Sprite::Create(spriteCommon_, width, height);
}

std::unique_ptr<Sprite> AssetFactory::CreateSprite(const TextureHandle& texture) {
    assert(spriteCommon_ != nullptr);
    return Sprite::Create(spriteCommon_, texture);
}

TextureHandle AssetFactory::LoadTexture(const std::string& filePath) {
    return textureManager_->LoadTexture(filePath);
}

} // namespace Engine
