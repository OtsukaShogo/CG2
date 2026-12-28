#include "Model.h"

#include <algorithm>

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

std::shared_ptr<Model> Model::CreateFromGltf(
    const std::string& filePath,
    ID3D12Device* device,
    TextureManager* textureManager) {
    auto model = std::make_shared<Model>();

    GltfModelData data;
    std::string error;
    if (!LoadGltfFile(filePath, data, error)) {
        DebugUtil::Log("[Model] glTF を読み込めなかったため、球で代用します: " + filePath + "（" + error + "）\n");
        model->mesh_.CreateSphere();
        model->mesh_.Upload(device);
        model->texture_ = textureManager->GetWhiteTexture();
        return model;
    }
    for (const std::string& warning : data.warnings) {
        DebugUtil::Log("[Model] " + filePath + ": " + warning + "\n");
    }

    // 画像は、使うものだけ、1回ずつテクスチャにする
    std::vector<TextureHandle> imageTextures(data.images.size());
    std::vector<bool> imageLoaded(data.images.size(), false);
    auto textureOf = [&](int32_t imageIndex) -> TextureHandle {
        if (imageIndex < 0 || static_cast<size_t>(imageIndex) >= data.images.size()) {
            return textureManager->GetWhiteTexture();
        }
        const size_t index = static_cast<size_t>(imageIndex);
        if (!imageLoaded[index]) {
            const GltfImage& image = data.images[index];
            if (!image.data.empty()) {
                imageTextures[index] = textureManager->LoadTextureFromMemory(filePath + "#image" + std::to_string(index), image.data.data(), image.data.size());
            } else if (!image.filePath.empty()) {
                imageTextures[index] = textureManager->LoadTexture(image.filePath, true); // glTF の色のテクスチャは sRGB
            } else {
                imageTextures[index] = textureManager->GetWhiteTexture();
            }
            imageLoaded[index] = true;
        }
        return imageTextures[index];
    };

    // 部分を作る（不透明なものを先に、半透明なものを後に描くように並べる）
    const std::vector<Matrix4x4> restPose = GetRestPoseWorlds(data);
    for (int32_t pass = 0; pass < 2; ++pass) {
        for (const GltfPrimitive& primitive : data.primitives) {
            const GltfMaterial* material = primitive.material >= 0 ? &data.materials[static_cast<size_t>(primitive.material)] : nullptr;
            const bool blend = material != nullptr && material->alphaMode == GltfAlphaMode::kBlend;
            if (blend != (pass == 1) || primitive.mesh.vertices.empty() || primitive.mesh.indices.empty()) {
                continue;
            }

            auto part = std::make_unique<ModelPart>();
            part->name = primitive.name;

            // 骨のあるものは、読み込んだときの骨の姿勢に合わせて、頂点を動かしておく
            MeshData meshData;
            SkinPrimitive(data, primitive, restPose, meshData.vertices);
            meshData.indices = primitive.mesh.indices;
            part->mesh.SetMeshData(std::move(meshData));
            part->mesh.Upload(device);

            if (material != nullptr) {
                part->materialName = material->name;
                part->texture = textureOf(material->baseColorImage);
                part->color = material->baseColor;
                part->doubleSided = material->doubleSided;
                part->alphaBlend = blend;
                switch (material->alphaMode) {
                case GltfAlphaMode::kOpaque: part->alphaCutoff = -1.0f; break;
                case GltfAlphaMode::kMask: part->alphaCutoff = material->alphaCutoff; break;
                case GltfAlphaMode::kBlend: part->alphaCutoff = 0.0f; break; // 完全に透明なところだけ描かない
                }
                // ハイライトは、つるつるなものほど強くする。VRM（アニメ調の見た目）は、ハイライトを出さない
                part->specularStrength = data.vrmVersion != 0 ? 0.0f : std::clamp(1.0f - material->roughness, 0.0f, 1.0f);
                // KHR_materials_unlit（光の影響なし）を守る。VRM の MToon は光を受ける見た目なので、ライティングする
                part->unlit = material->unlit && data.vrmVersion == 0;
                // VRM の MToon は、トゥーンの陰影で描く
                part->toon = material->toon;
                part->shadeColor = { material->shadeColor.x, material->shadeColor.y, material->shadeColor.z, 1.0f };
                part->shadeUsesTexture = material->shadeUsesTexture;
                part->toonShadeMin = material->toonShadeMin;
                part->toonShadeMax = material->toonShadeMax;
            } else {
                part->texture = textureManager->GetWhiteTexture();
                part->specularStrength = 0.0f;
            }
            model->parts_.push_back(std::move(part));
        }
    }
    if (model->parts_.empty()) {
        DebugUtil::Log("[Model] glTF に描ける三角形がないため、球で代用します: " + filePath + "\n");
        model->mesh_.CreateSphere();
        model->mesh_.Upload(device);
        model->texture_ = textureManager->GetWhiteTexture();
        return model;
    }
    model->texture_ = model->parts_.front()->texture;
    model->nodes_ = std::move(data.nodes);
    model->skins_ = std::move(data.skins);

    const char* kind = data.vrmVersion == 1 ? "VRM 0.x" : (data.vrmVersion == 2 ? "VRM 1.0" : "glTF");
    DebugUtil::Log("[Model] " + std::string(kind) + " を読み込みました: " + filePath +
        "（部分 " + std::to_string(model->parts_.size()) +
        "、三角形 " + std::to_string(model->GetTriangleCount()) +
        "、骨 " + std::to_string(model->nodes_.size()) + "）\n");
    return model;
}

bool Model::HasToonParts() const {
    for (const std::unique_ptr<ModelPart>& part : parts_) {
        if (part->toon) {
            return true;
        }
    }
    return false;
}

bool Model::ComputeLocalBounds(Vector3& outMin, Vector3& outMax) const {
    if (parts_.empty()) {
        return mesh_.ComputeLocalBounds(outMin, outMax);
    }
    bool found = false;
    for (const std::unique_ptr<ModelPart>& part : parts_) {
        Vector3 partMin;
        Vector3 partMax;
        if (!part->mesh.ComputeLocalBounds(partMin, partMax)) {
            continue;
        }
        if (!found) {
            outMin = partMin;
            outMax = partMax;
            found = true;
            continue;
        }
        outMin = { (std::min)(outMin.x, partMin.x), (std::min)(outMin.y, partMin.y), (std::min)(outMin.z, partMin.z) };
        outMax = { (std::max)(outMax.x, partMax.x), (std::max)(outMax.y, partMax.y), (std::max)(outMax.z, partMax.z) };
    }
    return found;
}

size_t Model::GetTriangleCount() const {
    if (parts_.empty()) {
        return mesh_.GetTriangleCount();
    }
    size_t count = 0;
    for (const std::unique_ptr<ModelPart>& part : parts_) {
        count += part->mesh.GetTriangleCount();
    }
    return count;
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
