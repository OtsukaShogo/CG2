#include "Object3d.h"
#include <cassert>
#include "Model.h"
#include "Object3dCommon.h"
#include "Camera.h"
#include "Math/TransformMatrix.h"
#include "Core/PipelineStateManager.h"
#include "Graphics/ConstantBufferAllocator.h"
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
    // カメラは、生成時は「今のカメラに従う」（CameraManager で切り替えると、一緒に切り替わる。SetCamera で固定できる）

    return object;
}

void Object3d::SetModel(std::shared_ptr<const Model> model) {
    if (model == nullptr) {
        return;
    }
    material_.SetTexture(model->GetTexture());
    model_ = std::move(model);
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
    } else {
        worldViewProjectionMatrix = worldMatrix; // カメラがない場合でも、一応処理は通るようにしておく
    }
    TransformationMatrix wvp;
    wvp.WVP = worldViewProjectionMatrix;
    wvp.World = worldMatrix;

    commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(wvp));

    // デフォルトカメラとは別のカメラで写すときは、ライティングに使うカメラの位置(b2)も、そのカメラに差し替える
    const bool useOwnCamera = camera != nullptr && camera != defaultCamera;
    if (useOwnCamera) {
        commandList->SetGraphicsRootConstantBufferView(
            static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), camera->GetCameraAddress(constantBuffers));
    }

    material_.Bind(commandList, constantBuffers);
    model_->GetMesh().Draw(commandList);

    // 差し替えたカメラの位置を、デフォルトカメラに戻す（後に描くオブジェクトのため）
    if (useOwnCamera) {
        commandList->SetGraphicsRootConstantBufferView(
            static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), common_->GetDefaultCameraAddress());
    }
}

std::optional<InspectorBounds> Object3d::GetInspectorBounds() const {
	if (model_ == nullptr) {
		return std::nullopt;
	}
	InspectorBounds bounds;
	if (!model_->GetMesh().ComputeLocalBounds(bounds.min, bounds.max)) {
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
