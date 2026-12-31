#include "Object3d.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include "Model.h"
#include "Animation/Animator.h"
#include "Animation/SpringBone.h"
#include "Object3dCommon.h"
#include "Camera.h"
#include "Math/TransformMatrix.h"
#include "Core/PipelineStateManager.h"
#include "Graphics/ConstantBufferAllocator.h"
#include <cctype>
#include "Editor/InspectorUtil.h"
#include "Serialization/Json.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

Object3d::Object3d() {}

Object3d::~Object3d() {}

std::unique_ptr<Object3d> Object3d::Create(
    std::shared_ptr<const Model> model,
    Object3dCommon* common) {
    assert(model != nullptr);
    assert(common != nullptr);
    auto object = std::make_unique<Object3d>();

    // マテリアル（1体ごと。色やUV変換を個別に持たせる。GPUリソースは持たないので生成コストは小さい）
    object->material_.SetTexture(model->GetTexture());

    object->model_ = std::move(model);
    object->common_ = common;
    object->BindAnimator();
    // カメラは、生成時は「今のカメラに従う」（CameraManager で切り替えると、一緒に切り替わる。SetCamera で固定できる）

    return object;
}

void Object3d::SetModel(std::shared_ptr<const Model> model) {
    if (model == nullptr) {
        return;
    }
    material_.SetTexture(model->GetTexture());
    model_ = std::move(model);
    BindAnimator();
}

void Object3d::BindAnimator() {
    // 骨のあるモデルなら、骨格を渡す（モデルを差し替えたときは、読み込んだときの姿勢に戻る）
    if (model_ != nullptr && model_->HasSkeleton()) {
        if (animator_ == nullptr) {
            animator_ = std::make_unique<Animator>();
        }
        animator_->Bind(model_->GetNodes(), model_->GetSkins());
    } else {
        animator_.reset();
    }
    // 表情（モデルを差し替えたら、すべて 0 から）
    expressionWeights_.assign(model_ != nullptr ? model_->GetExpressions().size() : 0, 0.0f);
    // 揺れもの（骨があり、揺れものの設定があるモデルだけ）
    if (animator_ != nullptr && !model_->GetSpringBones().IsEmpty()) {
        if (springBones_ == nullptr) {
            springBones_ = std::make_unique<SpringBoneSystem>();
        }
        springBones_->Setup(model_->GetSpringBones(), *animator_);
        if (springBones_->IsEmpty()) {
            springBones_.reset();
        }
    } else {
        springBones_.reset();
    }
}

void Object3d::UpdateAnimation(float deltaTime) {
    if (animator_ != nullptr) {
        animator_->Update(deltaTime);
        UpdateSpringBones(deltaTime);
    }
}

void Object3d::SetExpression(const std::string& name, float weight) {
    const int32_t index = model_ != nullptr ? model_->FindExpression(name) : -1;
    if (index >= 0 && static_cast<size_t>(index) < expressionWeights_.size()) {
        expressionWeights_[static_cast<size_t>(index)] = std::clamp(weight, 0.0f, 1.0f);
    }
}

float Object3d::GetExpression(const std::string& name) const {
    const int32_t index = model_ != nullptr ? model_->FindExpression(name) : -1;
    return index >= 0 && static_cast<size_t>(index) < expressionWeights_.size() ? expressionWeights_[static_cast<size_t>(index)] : 0.0f;
}

void Object3d::ResetExpressions() {
    std::fill(expressionWeights_.begin(), expressionWeights_.end(), 0.0f);
}

bool Object3d::HasExpressions() const {
    return model_ != nullptr && !model_->GetExpressions().empty();
}

void Object3d::UpdateSpringBones(float deltaTime) {
    if (animator_ == nullptr || springBones_ == nullptr) {
        return;
    }
    const Matrix4x4 world = MakeAffineMatrix(worldTransform_.scale, worldTransform_.rotate, worldTransform_.translate);
    springBones_->Update(*animator_, world, deltaTime);
}

void Object3d::Draw() {
    ID3D12GraphicsCommandList* commandList = common_->GetCommandList();
    ConstantBufferAllocator& constantBuffers = common_->GetConstantBuffers();

    // 写すカメラ（今のカメラ / 固定したカメラ。デバッグカメラ使用中は、デバッグカメラに置き換わる）
    const Camera* camera = common_->GetDrawCamera(followActiveCamera_, camera_);
    const Camera* defaultCamera = common_->GetDefaultCamera(); // PreDraw でセットしたカメラ

    // ワールド行列を作り直し、ビュープロジェクションと合成してWVP定数バッファへ書き込む
    // （定数バッファは描画ごとにアロケータから切り出すので、同じフレーム内で何度描いても上書きされない）
    Matrix4x4 worldMatrix = MakeAffineMatrix(
        worldTransform_.scale,
        worldTransform_.rotate,
        worldTransform_.translate
    );
    Matrix4x4 worldViewProjectionMatrix;
    if (camera) {
        const Matrix4x4& viewProjectionMatrix = camera->GetViewProjectionMatrix();
        worldViewProjectionMatrix = Multiply(worldMatrix, viewProjectionMatrix);
        drawViewProjection_ = viewProjectionMatrix;
        drawAspect_ = camera->GetAspectRatio() > 0.0f ? 1.0f / camera->GetAspectRatio() : 1.0f;
        drawProjectionScale_ = camera->GetProjectionMatrix().m[1][1];
    } else {
        worldViewProjectionMatrix = worldMatrix; // カメラがない場合でも、一応処理は通るようにしておく
        drawViewProjection_ = MakeIdentity4x4();
        drawAspect_ = 1.0f;
        drawProjectionScale_ = 1.0f;
    }
    drawWorld_ = worldMatrix;
    TransformationMatrix wvp;
    wvp.WVP = worldViewProjectionMatrix;
    wvp.World = worldMatrix;
    wvp.WorldInverseTranspose = Transpose(Inverse(worldMatrix));

    commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(wvp));

    // デフォルトカメラとは別のカメラで写すときは、ライティングに使うカメラの位置(b2)も、そのカメラに差し替える
    const bool useOwnCamera = camera != nullptr && camera != defaultCamera;
    if (useOwnCamera) {
        commandList->SetGraphicsRootConstantBufferView(
            static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), camera->GetCameraAddress(constantBuffers));
    }

    // 足元の影（描く部分を集めて、後でまとめて描く）
    Object3dShadowRequest shadow;
    Object3dShadowRequest* shadowRequest = nullptr;
    if (shadowEnabled_ && camera != nullptr) {
        Vector3 boundsMin{};
        Vector3 boundsMax{};
        const float bottom = model_->ComputeLocalBounds(boundsMin, boundsMax) ? boundsMin.y * worldTransform_.scale.y : 0.0f;
        shadow.model = model_;
        shadow.world = worldMatrix;
        shadow.viewProjection = drawViewProjection_;
        shadow.planeY = worldTransform_.translate.y + bottom + shadowHeightOffset_;
        shadow.opacity = shadowOpacity_;
        shadowRequest = &shadow;
    }

    if (model_->HasParts()) {
        DrawParts(commandList, constantBuffers, shadowRequest);
    } else {
        material_.Bind(commandList, constantBuffers);
        model_->GetMesh().Draw(commandList);
        if (shadowRequest != nullptr) {
            shadow.parts.push_back({ &model_->GetMesh(), 0, {} });
        }
    }
    if (shadowRequest != nullptr && !shadow.parts.empty()) {
        common_->AddShadow(std::move(shadow));
    }

    // 差し替えたカメラの位置を、デフォルトカメラに戻す（後に描くオブジェクトのため）
    if (useOwnCamera) {
        commandList->SetGraphicsRootConstantBufferView(
            static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), common_->GetDefaultCameraAddress());
    }
}

float Object3d::OutlineWidthOf(const ModelPart& part, float& mode) const {
    mode = 1.0f;
    switch (outlineMode_) {
    case OutlineMode::kNone:
        return 0.0f;
    case OutlineMode::kFile:
        if (part.outlineMode == GltfOutlineMode::kNone || part.alphaBlend) {
            return 0.0f;
        }
        mode = part.outlineMode == GltfOutlineMode::kScreen ? 2.0f : 1.0f;
        return part.outlineWidth * outlineWidthScale_;
    case OutlineMode::kAll: {
        // 半透明・目・顔のパーツ（眉・まつげ・口など）には描かない（VRoid の名前: 〜_EYE・〜_FACE）
        if (part.alphaBlend) {
            return 0.0f;
        }
        for (const std::string* name : { &part.materialName, &part.name }) {
            std::string lower = *name;
            for (char& c : lower) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (lower.find("eye") != std::string::npos || name->find("_FACE") != std::string::npos) {
                return 0.0f;
            }
        }
        return outlineWidth_;
    }
    }
    return 0.0f;
}

D3D12_VERTEX_BUFFER_VIEW Object3d::UploadMorphedVertices(const ModelPart& part, const std::vector<float>& weights, MorphCache& cache,
    ConstantBufferAllocator& constantBuffers) {
    const std::vector<VertexData>& baseVertices = part.mesh.GetVertices();
    bool active = false;
    for (float weight : weights) {
        active = active || weight > 0.0f;
    }
    if (!active || baseVertices.empty()) {
        return {};
    }
    // 強さか、元の頂点が変わったときだけ、作り直す（ふつうのメモリの上で計算する）
    if (cache.source != baseVertices.data() || cache.vertices.size() != baseVertices.size() || cache.weights != weights) {
        cache.vertices = baseVertices;
        for (size_t t = 0; t < weights.size() && t < part.morphTargets.size(); ++t) {
            const float weight = (std::min)(weights[t], 1.0f);
            if (weight <= 0.0f) {
                continue;
            }
            const GltfMorphTarget& target = part.morphTargets[t];
            const size_t positionCount = (std::min)(target.positions.size(), cache.vertices.size());
            for (size_t v = 0; v < positionCount; ++v) {
                cache.vertices[v].position.x += target.positions[v].x * weight;
                cache.vertices[v].position.y += target.positions[v].y * weight;
                cache.vertices[v].position.z += target.positions[v].z * weight;
            }
            const size_t normalCount = (std::min)(target.normals.size(), cache.vertices.size());
            for (size_t v = 0; v < normalCount; ++v) {
                cache.vertices[v].normal.x += target.normals[v].x * weight;
                cache.vertices[v].normal.y += target.normals[v].y * weight;
                cache.vertices[v].normal.z += target.normals[v].z * weight;
            }
        }
        cache.source = baseVertices.data();
        cache.weights = weights;
    }
    // GPU へ送るメモリには、書くだけ（読むと、とても遅い）
    const size_t bytes = sizeof(VertexData) * cache.vertices.size();
    ConstantBufferAllocator::Allocation allocation = constantBuffers.Allocate(bytes);
    std::memcpy(allocation.cpu, cache.vertices.data(), bytes);
    D3D12_VERTEX_BUFFER_VIEW view{};
    view.BufferLocation = allocation.gpu;
    view.SizeInBytes = static_cast<UINT>(bytes);
    view.StrideInBytes = sizeof(VertexData);
    return view;
}

void Object3d::DrawParts(ID3D12GraphicsCommandList* commandList, ConstantBufferAllocator& constantBuffers, Object3dShadowRequest* shadow) {
    // 部分（glTF のマテリアルごと）に、色・テクスチャ・透明の扱い・裏面を描くかを変えて描く。
    // Object3d の色は、部分の色に掛ける。テクスチャを差し替えている（モデルのものと違う）ときは、すべての部分をそのテクスチャで描く
    const Material::ConstantData& base = material_.GetConstantData();
    const D3D12_GPU_DESCRIPTOR_HANDLE objectTexture = material_.GetTextureHandle();
    const bool overrideTexture = objectTexture.ptr != model_->GetTexture().gpuHandle.ptr;

    // 骨の行列（スキンごとに 1度だけ作って、定数バッファへ送る）
    std::vector<D3D12_GPU_VIRTUAL_ADDRESS> palettes(model_->GetSkins().size(), 0);
    auto paletteOf = [&](size_t skin) -> D3D12_GPU_VIRTUAL_ADDRESS {
        if (palettes[skin] != 0) {
            return palettes[skin];
        }
        constexpr size_t kCount = PipelineStateManager::kMaxSkinJoints;
        ConstantBufferAllocator::Allocation allocation = constantBuffers.Allocate(sizeof(Matrix4x4) * kCount);
        Matrix4x4* matrices = static_cast<Matrix4x4*>(allocation.cpu);
        if (animator_ != nullptr) {
            animator_->ComputeSkinMatrices(skin, skinMatrices_);
        } else {
            skinMatrices_.clear();
        }
        const Matrix4x4 identity = MakeIdentity4x4();
        for (size_t i = 0; i < kCount; ++i) {
            matrices[i] = i < skinMatrices_.size() ? skinMatrices_[i] : identity;
        }
        palettes[skin] = allocation.gpu;
        return allocation.gpu;
    };

    // 表情: 部分ごと・表情の形ごとの強さを足し合わせる（まばたき・口の形を止める表情は、その分を弱める）
    const std::vector<std::unique_ptr<ModelPart>>& parts = model_->GetParts();
    const std::vector<Model::Expression>& expressions = model_->GetExpressions();
    bool anyMorph = false;
    for (float weight : expressionWeights_) {
        anyMorph = anyMorph || weight > 0.0f;
    }
    if (anyMorph) {
        morphCache_.resize(parts.size());
        morphViews_.assign(parts.size(), D3D12_VERTEX_BUFFER_VIEW{});
        morphWeights_.resize(parts.size());
        for (size_t p = 0; p < parts.size(); ++p) {
            morphWeights_[p].assign(parts[p]->morphTargets.size(), 0.0f);
        }
        float blinkBlock = 0.0f;
        float mouthBlock = 0.0f;
        for (size_t e = 0; e < expressions.size() && e < expressionWeights_.size(); ++e) {
            if (expressions[e].blocksBlink) {
                blinkBlock = (std::max)(blinkBlock, expressionWeights_[e]);
            }
            if (expressions[e].blocksMouth) {
                mouthBlock = (std::max)(mouthBlock, expressionWeights_[e]);
            }
        }
        for (size_t e = 0; e < expressions.size() && e < expressionWeights_.size(); ++e) {
            const Model::Expression& expression = expressions[e];
            float weight = expressionWeights_[e];
            if (expression.isBinary) {
                weight = weight >= 0.5f ? 1.0f : 0.0f;
            }
            const std::string& name = expression.name;
            if (name == "blink" || name == "blinkLeft" || name == "blinkRight") {
                weight *= 1.0f - blinkBlock;
            } else if (name == "aa" || name == "ih" || name == "ou" || name == "ee" || name == "oh") {
                weight *= 1.0f - mouthBlock;
            }
            if (weight <= 0.0f) {
                continue;
            }
            for (const Model::Expression::Bind& bind : expression.binds) {
                morphWeights_[bind.part][bind.target] += weight * bind.weight;
            }
        }
    }

    for (size_t partIndex = 0; partIndex < parts.size(); ++partIndex) {
        const std::unique_ptr<ModelPart>& part = parts[partIndex];
        Material::ConstantData data = base;
        data.color = { base.color.x * part->color.x, base.color.y * part->color.y, base.color.z * part->color.z, base.color.w * part->color.w };
        data.alphaCutoff = part->alphaCutoff;
        data.specularStrength = base.specularStrength * part->specularStrength;
        if (part->unlit) {
            data.enableLighting = 0;
        }
        if (part->toon) {
            // トゥーン: 境目を、このオブジェクトの shift だけずらす（光の当たり方に足すのと同じ）
            data.toonEnabled = 1;
            data.shadeColor = {
                part->shadeColor.x * toonShadeColor_.x * base.color.x,
                part->shadeColor.y * toonShadeColor_.y * base.color.y,
                part->shadeColor.z * toonShadeColor_.z * base.color.z,
                1.0f };
            data.toonShadeMin = part->toonShadeMin - toonShadeShift_;
            data.toonShadeMax = part->toonShadeMax - toonShadeShift_;
            data.toonShadeTexture = part->shadeUsesTexture ? 1 : 0;
        }
        // 骨で動かす部分は、骨付き用のパイプラインで、骨の行列を積んで描く
        const bool skinned = part->skin >= 0 && static_cast<size_t>(part->skin) < palettes.size() && part->mesh.HasSkin();
        common_->SetPartPipeline(part->doubleSided, part->alphaBlend, skinned);
        if (skinned) {
            commandList->SetGraphicsRootConstantBufferView(
                static_cast<UINT>(PipelineStateManager::RootParameter::kSkinning), paletteOf(static_cast<size_t>(part->skin)));
        }
        Material::BindData(commandList, constantBuffers, data, overrideTexture ? objectTexture : part->texture.gpuHandle);
        // 表情のある部分: 頂点に表情の形を足したものを、このフレームだけのバッファに書いて描く
        // （同じ頂点の部分（顔をマテリアルごとに分けたもの）は、最初の部分で作ったものを使う）
        D3D12_VERTEX_BUFFER_VIEW morphView{};
        if (anyMorph) {
            const size_t owner = part->morphSource >= 0 ? static_cast<size_t>(part->morphSource) : partIndex;
            if (owner < morphViews_.size() && owner < morphWeights_.size()) {
                if (morphViews_[owner].BufferLocation == 0) {
                    morphViews_[owner] = UploadMorphedVertices(*parts[owner], morphWeights_[owner], morphCache_[owner], constantBuffers);
                }
                morphView = morphViews_[owner];
            }
        }
        const bool morphed = morphView.BufferLocation != 0;
        if (morphed) {
            part->mesh.DrawWithVertices(commandList, morphView);
        } else {
            part->mesh.Draw(commandList);
        }

        // 輪郭線: 同じ頂点を、法線の向きにふくらませて、裏面だけ描く（テクスチャは、今積んだもののまま。抜くところを合わせる）
        float outlineMode = 1.0f;
        const float outlineWidth = OutlineWidthOf(*part, outlineMode);
        if (outlineWidth > 0.0f) {
            Object3dExtraParams params;
            params.wvp = Multiply(drawWorld_, drawViewProjection_);
            params.world = drawWorld_;
            params.viewProjection = drawViewProjection_;
            params.params[0] = outlineWidth;
            params.params[1] = outlineMode;
            params.params[2] = drawAspect_;
            // 細すぎる線（途切れてギザギザに見える）は、いちばん細いときの太さまでふくらませ、そのぶん薄くする
            params.vec[0] = common_->GetSceneHeight(); // 描いている範囲の高さ（ピクセル）
            params.vec[1] = drawProjectionScale_;
            params.vec[2] = kOutlineMinPixels;
            struct OutlineMaterial {
                Vector4 color;
                float lightingMix;
                float alphaCutoff;
                float pad[2];
                Matrix4x4 uvTransform;
            } outline{};
            outline.color = {
                part->outlineColor.x * outlineColor_.x, part->outlineColor.y * outlineColor_.y, part->outlineColor.z * outlineColor_.z, 1.0f };
            outline.lightingMix = part->outlineLightingMix;
            outline.alphaCutoff = data.alphaCutoff;
            outline.uvTransform = data.uvTransform;
            common_->SetOutlinePipeline(skinned);
            commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(params));
            commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kMaterial), constantBuffers.Upload(outline));
            if (morphed) {
                part->mesh.DrawWithVertices(commandList, morphView);
            } else {
                part->mesh.Draw(commandList);
            }
            // 次の部分のために、いつもの行列に戻す
            TransformationMatrix wvp;
            wvp.WVP = params.wvp;
            wvp.World = drawWorld_;
            wvp.WorldInverseTranspose = Transpose(Inverse(drawWorld_));
            commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(wvp));
        }

        // 足元の影（半透明の部分は、影に入れない）
        if (shadow != nullptr && !part->alphaBlend) {
            shadow->parts.push_back({ &part->mesh, skinned ? paletteOf(static_cast<size_t>(part->skin)) : 0, morphView });
        }
    }
    common_->RestorePartPipeline(); // 後に描くオブジェクトのため
}

std::optional<InspectorBounds> Object3d::GetInspectorBounds() const {
	if (model_ == nullptr) {
		return std::nullopt;
	}
	InspectorBounds bounds;
	if (!model_->ComputeLocalBounds(bounds.min, bounds.max)) {
		return std::nullopt;
	}
	bounds.world = MakeAffineMatrix(worldTransform_.scale, worldTransform_.rotate, worldTransform_.translate);
	return bounds;
}

void Object3d::OnInspect(InspectorFields& fields) {
	fields.Transform("Transform", worldTransform_);
	fields.Color("Color", material_.GetColor());
	bool lighting = material_.IsLightingEnabled();
	fields.Bool("Enable Lighting", lighting);
	material_.SetEnableLighting(lighting);
	fields.Float("Shininess", material_.GetShininess(), 0.5f, 1.0f, 1000.0f);
}

} // namespace Engine
