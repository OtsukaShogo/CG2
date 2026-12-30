#include "Model.h"

#include <algorithm>
#include <cstring>

#include "Core/DebugUtil.h"
#include "Core/PipelineStateManager.h"

namespace Engine {

namespace {

    // 同じ並びの値か（中身をそのまま比べる）
    template <class T>
    bool SameValues(const std::vector<T>& a, const std::vector<T>& b) {
        return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), sizeof(T) * a.size()) == 0);
    }

    // 2つの部分の、頂点と表情の形が同じか（同じなら、表情を付けた頂点を共有できる）
    bool SameMorphSource(const ModelPart& a, const ModelPart& b) {
        if (!SameValues(a.mesh.GetVertices(), b.mesh.GetVertices()) || a.morphTargets.size() != b.morphTargets.size()) {
            return false;
        }
        for (size_t t = 0; t < a.morphTargets.size(); ++t) {
            if (!SameValues(a.morphTargets[t].positions, b.morphTargets[t].positions) ||
                !SameValues(a.morphTargets[t].normals, b.morphTargets[t].normals)) {
                return false;
            }
        }
        return true;
    }

} // namespace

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

            // 読み込んだときの姿勢での頂点（大きさの箱に使う。骨で動かせないものは、この頂点で描く）
            std::vector<VertexData> restVertices;
            SkinPrimitive(data, primitive, restPose, restVertices);
            ComputeBounds(restVertices, part->restMin, part->restMax);

            // 骨のあるものは、バインドポーズの頂点と、骨の番号・重みを GPU へ送り、GPU で骨に合わせて動かす
            const bool hasSkin = primitive.skin >= 0 && static_cast<size_t>(primitive.skin) < data.skins.size()
                && primitive.joints.size() == primitive.mesh.vertices.size();
            const size_t jointCount = hasSkin ? data.skins[static_cast<size_t>(primitive.skin)].joints.size() : 0;
            MeshData meshData;
            if (hasSkin && jointCount <= PipelineStateManager::kMaxSkinJoints) {
                meshData.vertices = primitive.mesh.vertices;
                std::vector<SkinVertexData> skin(primitive.joints.size());
                for (size_t v = 0; v < skin.size(); ++v) {
                    const Vector4& w = primitive.weights[v];
                    skin[v].weights[0] = w.x;
                    skin[v].weights[1] = w.y;
                    skin[v].weights[2] = w.z;
                    skin[v].weights[3] = w.w;
                    for (size_t c = 0; c < 4; ++c) {
                        skin[v].joints[c] = primitive.joints[v][c];
                    }
                }
                part->mesh.SetSkinData(std::move(skin));
                part->skin = primitive.skin;
                part->morphTargets = primitive.morphTargets; // 表情は、読み込んだときの姿勢の頂点に足す
            } else {
                if (hasSkin) {
                    DebugUtil::Log("[Model] " + filePath + ": 部分 \"" + primitive.name + "\" は骨が " + std::to_string(jointCount) +
                        " 本あり、上限（" + std::to_string(PipelineStateManager::kMaxSkinJoints) + " 本）を超えるので、骨で動かしません\n");
                }
                meshData.vertices = std::move(restVertices);
                if (!hasSkin) {
                    part->morphTargets = primitive.morphTargets; // 骨のない部分（ノードの変換は、頂点と同じく反映済み）
                }
            }
            part->meshIndex = primitive.meshIndex;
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
                part->outlineMode = material->outlineMode;
                part->outlineWidth = material->outlineWidth;
                part->outlineColor = material->outlineColor;
                part->outlineLightingMix = material->outlineLightingMix;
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
    // 頂点と表情の形が同じ部分（1つのメッシュを、マテリアルごとに分けたもの。VRoid の顔は 8 つ）は、
    // 表情を付けた頂点を、最初の部分で 1 回だけ作って共有する（表情の形も、最初の部分だけが持つ）
    for (size_t p = 0; p < model->parts_.size(); ++p) {
        ModelPart& part = *model->parts_[p];
        if (part.morphTargets.empty()) {
            continue;
        }
        for (size_t q = 0; q < p; ++q) {
            const ModelPart& owner = *model->parts_[q];
            if (owner.morphSource < 0 && owner.meshIndex == part.meshIndex && SameMorphSource(owner, part)) {
                part.morphSource = static_cast<int32_t>(q);
                part.morphTargets.clear();
                part.morphTargets.shrink_to_fit();
                break;
            }
        }
    }
    model->nodes_ = std::move(data.nodes);
    model->skins_ = std::move(data.skins);
    model->humanBones_ = std::move(data.humanBones);
    model->springBones_ = std::move(data.springBones);
    // 表情: glTF のメッシュの番号を、部分の番号に直す（1つのメッシュが、マテリアルごとに複数の部分に分かれている）
    for (const GltfExpression& source : data.expressions) {
        Expression expression;
        expression.name = source.name;
        expression.isBinary = source.isBinary;
        expression.blocksBlink = source.blocksBlink;
        expression.blocksMouth = source.blocksMouth;
        for (const GltfExpression::Bind& bind : source.binds) {
            for (size_t p = 0; p < model->parts_.size(); ++p) {
                const ModelPart& part = *model->parts_[p];
                if (part.meshIndex == bind.mesh && bind.index >= 0 && static_cast<size_t>(bind.index) < part.morphTargets.size() &&
                    !part.morphTargets[static_cast<size_t>(bind.index)].positions.empty()) {
                    expression.binds.push_back({ p, static_cast<size_t>(bind.index), bind.weight });
                }
            }
        }
        model->expressions_.push_back(std::move(expression));
    }
    for (AnimationClip& clip : data.animations) {
        model->animations_.push_back(std::make_shared<const AnimationClip>(std::move(clip)));
    }

    const char* kind = data.vrmVersion == 1 ? "VRM 0.x" : (data.vrmVersion == 2 ? "VRM 1.0" : "glTF");
    DebugUtil::Log("[Model] " + std::string(kind) + " を読み込みました: " + filePath +
        "（部分 " + std::to_string(model->parts_.size()) +
        "、三角形 " + std::to_string(model->GetTriangleCount()) +
        "、骨 " + std::to_string(model->nodes_.size()) +
        "、アニメーション " + std::to_string(model->animations_.size()) + "）\n");
    return model;
}

int32_t Model::FindExpression(const std::string& name) const {
    for (size_t i = 0; i < expressions_.size(); ++i) {
        if (expressions_[i].name == name) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

std::shared_ptr<const AnimationClip> Model::FindAnimation(const std::string& name) const {
    for (const std::shared_ptr<const AnimationClip>& clip : animations_) {
        if (clip->name == name) {
            return clip;
        }
    }
    return nullptr;
}

bool Model::HasToonParts() const {
    for (const std::unique_ptr<ModelPart>& part : parts_) {
        if (part->toon) {
            return true;
        }
    }
    return false;
}

void Model::ComputeBounds(const std::vector<VertexData>& vertices, Vector3& outMin, Vector3& outMax) {
    if (vertices.empty()) {
        outMin = { 0.0f, 0.0f, 0.0f };
        outMax = { 0.0f, 0.0f, 0.0f };
        return;
    }
    outMin = { vertices[0].position.x, vertices[0].position.y, vertices[0].position.z };
    outMax = outMin;
    for (const VertexData& vertex : vertices) {
        outMin = { (std::min)(outMin.x, vertex.position.x), (std::min)(outMin.y, vertex.position.y), (std::min)(outMin.z, vertex.position.z) };
        outMax = { (std::max)(outMax.x, vertex.position.x), (std::max)(outMax.y, vertex.position.y), (std::max)(outMax.z, vertex.position.z) };
    }
}

const std::vector<std::shared_ptr<const AnimationClip>>& Model::GetClipsFor(const AnimationSet& set) const {
    // 1度当てたものは、覚えておいて使い回す（ファイルのパスごと）
    if (auto found = retargetedClips_.find(set.path); found != retargetedClips_.end()) {
        return found->second;
    }
    std::vector<std::shared_ptr<const AnimationClip>>& clips = retargetedClips_[set.path];
    for (const std::shared_ptr<const AnimationClip>& clip : set.clips) {
        std::shared_ptr<AnimationClip> retargeted = RetargetAnimation(set, *clip, nodes_, humanBones_);
        if (retargeted->channels.empty()) {
            DebugUtil::Log("[Model] アニメーション \"" + clip->name + "\"（" + set.path + "）に、このモデルの骨に合うものがありません\n");
        }
        clips.push_back(std::move(retargeted));
    }
    return clips;
}

bool Model::ComputeLocalBounds(Vector3& outMin, Vector3& outMax) const {
    if (parts_.empty()) {
        return mesh_.ComputeLocalBounds(outMin, outMax);
    }
    bool found = false;
    for (const std::unique_ptr<ModelPart>& part : parts_) {
        const Vector3 partMin = part->restMin;
        const Vector3 partMax = part->restMax;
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
