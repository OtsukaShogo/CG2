#include "AssetFactory.h"
#include "Core/DirectXCommon.h"
#include <cassert>

namespace Engine {

void AssetFactory::Initialize(DirectXCommon* dx, TextureManager* textureManager) {
    assert(textureManager != nullptr);
    device_ = dx->GetDevice();
    textureManager_ = textureManager;
}

std::shared_ptr<Model> AssetFactory::CreateModel(const std::string& directoryPath, const std::string& filename) {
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
