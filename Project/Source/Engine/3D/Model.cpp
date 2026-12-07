#include "Model.h"

#include "../Core/DebugUtil.h"

namespace Engine {

std::shared_ptr<Model> Model::CreateFromObj(
    const std::string& directoryPath,
    const std::string& filename,
    ID3D12Device* device,
    ID3D12GraphicsCommandList* commandList,
    ID3D12DescriptorHeap* srvHeap,
    uint32_t descriptorSizeSRV) {
    auto model = std::make_shared<Model>();

    // Mesh生成（OBJファイル読み込み）。読み込めなかった場合は、見た目で気付けるよう球で代用する
    if (!model->mesh_.LoadObjFile(directoryPath, filename)) {
        DebugUtil::Log("[Model] モデルを読み込めなかったため、球で代用します: " + directoryPath + "/" + filename + "\n");
        model->mesh_.CreateSphere();
    }
    model->mesh_.Upload(device);

    // OBJのmtlで指定されたテクスチャを読み込む。指定がない場合は白テクスチャを使う
    // （GPUへのアップロードが完了するまでtextureを生かしておく必要があるため、Model側で保持する）
    const std::string& texturePath = model->mesh_.GetTextureFilePath();
    if (texturePath.empty()) {
        model->texture_ = TextureManager::GetInstance()->GetWhiteTexture();
    } else {
        model->texture_ = TextureManager::GetInstance()->LoadTexture(
            texturePath, device, commandList, srvHeap, descriptorSizeSRV);
    }

    return model;
}

std::shared_ptr<Model> Model::CreateSphere(ID3D12Device* device) {
    return CreatePrimitive(PrimitiveType::kSphere, device);
}

std::shared_ptr<Model> Model::CreatePrimitive(PrimitiveType type, ID3D12Device* device) {
    auto model = std::make_shared<Model>();

    model->mesh_.SetMeshData(MakePrimitiveMeshData(type));
    model->mesh_.Upload(device);
    model->texture_ = TextureManager::GetInstance()->GetWhiteTexture(); // 色だけで描画できるように白を使う

    return model;
}

} // namespace Engine
