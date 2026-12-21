#include "Model.h"

#include "Core/DebugUtil.h"

namespace Engine {

std::shared_ptr<Model> Model::CreateFromObj(
    const std::string& directoryPath,
    const std::string& filename,
    ID3D12Device* device,
    TextureManager* textureManager) {
    auto model = std::make_shared<Model>();

    // Mesh生成（OBJファイル読み込み）。読み込めなかった場合は、見た目で気付けるよう球で代用する
    if (!model->mesh_.LoadObjFile(directoryPath, filename)) {
        DebugUtil::Log("[Model] モデルを読み込めなかったため、球で代用します: " + directoryPath + "/" + filename + "\n");
        model->mesh_.CreateSphere();
    }
    model->mesh_.Upload(device);

    // OBJのmtlで指定されたテクスチャを読み込む。指定がない場合は白テクスチャを使う
    const std::string& texturePath = model->mesh_.GetTextureFilePath();
    if (texturePath.empty()) {
        model->texture_ = textureManager->GetWhiteTexture();
    } else {
        model->texture_ = textureManager->LoadTexture(texturePath);
    }

    return model;
}

std::shared_ptr<Model> Model::CreateSphere(ID3D12Device* device, const TextureManager* textureManager) {
    return CreatePrimitive(PrimitiveType::kSphere, device, textureManager);
}

std::shared_ptr<Model> Model::CreatePrimitive(PrimitiveType type, ID3D12Device* device, const TextureManager* textureManager) {
    auto model = std::make_shared<Model>();

    model->mesh_.SetMeshData(MakePrimitiveMeshData(type));
    model->mesh_.Upload(device);
    model->texture_ = textureManager->GetWhiteTexture(); // 色だけで描画できるように白を使う

    return model;
}

} // namespace Engine
