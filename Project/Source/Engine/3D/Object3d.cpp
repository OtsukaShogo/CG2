#include "Object3d.h"
#include <cassert>
#include "Model.h"
#include "Object3dCommon.h"
#include "../Math/TransformMatrix.h"
#include "../Core/PipelineStateManager.h"
#include "../Graphics/ConstantBufferAllocator.h"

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

    return object;
}

void Object3d::Draw() {
    ID3D12GraphicsCommandList* commandList = common_->GetCommandList();
    ConstantBufferAllocator& constantBuffers = common_->GetConstantBuffers();

    // ワールド行列を作り直し、ビュープロジェクションと合成してWVP定数バッファへ書き込む
    // （定数バッファは描画ごとにアロケータから切り出すので、同じフレーム内で何度描いても上書きされない）
    Matrix4x4 worldMatrix = MakeAffineMatrix(
        worldTransform_.scale,
        worldTransform_.rotate,
        worldTransform_.translate
    );
    TransformationMatrix wvp;
    wvp.WVP = Multiply(worldMatrix, common_->GetViewProjection());
    wvp.World = worldMatrix;

    commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(wvp));

    material_.Bind(commandList, constantBuffers);
    model_->GetMesh().Draw(commandList);
}

} // namespace Engine
