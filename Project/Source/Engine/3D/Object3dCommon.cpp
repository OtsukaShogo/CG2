#include "Object3dCommon.h"
#include <cassert>
#include <cmath>
#include "CameraManager.h"
#include "Camera.h"
#include "Graphics/ConstantBufferAllocator.h"
#include "Graphics/Mesh.h"

namespace Engine {

void Object3dCommon::Initialize(
	std::shared_ptr<const FrameContext> frameContext,
	PipelineStateManager* psoMgr,
	CameraManager* cameraMgr) {
	assert(frameContext != nullptr);
	assert(psoMgr != nullptr);
	assert(cameraMgr != nullptr);

	frameContext_ = std::move(frameContext);
	psoMgr_ = psoMgr;
	cameraMgr_ = cameraMgr;
	ResetLight();
}

void Object3dCommon::Finalize() {
	frameContext_.reset();
	psoMgr_ = nullptr;
	cameraMgr_ = nullptr;
}

void Object3dCommon::PreDraw(BlendMode blendMode) {
	ID3D12GraphicsCommandList* commandList = frameContext_->commandList;
	ConstantBufferAllocator& constantBuffers = *frameContext_->constantBuffers;

	psoMgr_->SetPipeline(commandList, PipelineStateManager::kObject3D, blendMode);
	blendMode_ = blendMode;
	boundBlendMode_ = blendMode;
	boundDoubleSided_ = false;
	boundSkinned_ = false;
	boundValid_ = true;

	// ライト(b1)とデフォルトカメラ(b2)は、ほとんどのオブジェクトで同じなので、ここで1度だけセットする
	// （別のカメラを設定した Object3d は、描くときだけ差し替える）
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), light_.GetDirectionalLightAddress(constantBuffers));
	defaultCameraAddress_ = GetDefaultCamera()->GetCameraAddress(constantBuffers);
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), defaultCameraAddress_);
}

void Object3dCommon::SetPartPipeline(bool doubleSided, bool alphaBlend, bool skinned) {
	const BlendMode blendMode = (alphaBlend && blendMode_ == BlendMode::kNone) ? BlendMode::kNormal : blendMode_;
	if (boundValid_ && blendMode == boundBlendMode_ && doubleSided == boundDoubleSided_ && skinned == boundSkinned_) {
		return; // 同じなら、積み直さない
	}
	psoMgr_->SetObject3DPipelineState(frameContext_->commandList, blendMode, doubleSided, skinned);
	boundBlendMode_ = blendMode;
	boundDoubleSided_ = doubleSided;
	boundSkinned_ = skinned;
	boundValid_ = true;
}

void Object3dCommon::SetOutlinePipeline(bool skinned) {
	psoMgr_->SetObject3DExtraPipelineState(frameContext_->commandList, false, skinned);
	boundValid_ = false;
}

void Object3dCommon::FlushShadows() {
	if (shadows_.empty() || frameContext_ == nullptr || frameContext_->commandList == nullptr) {
		shadows_.clear();
		return;
	}
	ID3D12GraphicsCommandList* commandList = frameContext_->commandList;
	ConstantBufferAllocator& constantBuffers = *frameContext_->constantBuffers;
	// 別のパイプライン（パーティクルなど）の後でも描けるように、ルートシグネチャから積み直す
	commandList->SetGraphicsRootSignature(psoMgr_->GetRootSignature());
	commandList->OMSetStencilRef(0);
	Vector3 light = light_.GetDirectionalLight()->direction;
	const float length = std::sqrt(light.x * light.x + light.y * light.y + light.z * light.z);
	light = length > 1.0e-6f ? Vector3{ light.x / length, light.y / length, light.z / length } : Vector3{ 0.0f, -1.0f, 0.0f };

	int32_t bound = -1; // 今のパイプライン（0: 骨なし、1: 骨あり）
	for (const Object3dShadowRequest& request : shadows_) {
		Object3dExtraParams params;
		params.world = request.world;
		params.viewProjection = request.viewProjection;
		params.wvp = Multiply(request.world, request.viewProjection);
		params.vec[0] = light.x;
		params.vec[1] = light.y;
		params.vec[2] = light.z;
		params.vec[3] = request.planeY;
		params.params[1] = 3.0f;    // 影
		params.params[2] = 0.003f;  // 床と重なってちらつかないよう、少し浮かせる
		commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(params));
		const Vector4 color = { 0.0f, 0.0f, 0.0f, request.opacity };
		commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kMaterial), constantBuffers.Upload(color));
		for (const Object3dShadowRequest::Part& part : request.parts) {
			if (part.mesh == nullptr) {
				continue;
			}
			const bool skinned = part.palette != 0;
			if (bound != (skinned ? 1 : 0)) {
				psoMgr_->SetObject3DExtraPipelineState(commandList, true, skinned);
				bound = skinned ? 1 : 0;
			}
			if (skinned) {
				commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kSkinning), part.palette);
			}
			if (part.vertices.BufferLocation != 0) {
				part.mesh->DrawWithVertices(commandList, part.vertices);
			} else {
				part.mesh->Draw(commandList);
			}
		}
	}
	shadows_.clear();
	boundValid_ = false; // 3D を続けて描くときは、PreDraw からやり直す
}

D3D12_GPU_VIRTUAL_ADDRESS Object3dCommon::GetLightAddress() const {
	return light_.GetDirectionalLightAddress(*frameContext_->constantBuffers);
}

const Camera* Object3dCommon::GetDefaultCamera() const {
	return cameraMgr_->GetActiveCamera();
}

const Camera* Object3dCommon::GetDrawCamera(bool followActiveCamera, const CameraHandle& camera) const {
	if (followActiveCamera) {
		return GetDefaultCamera();
	}
	if (!camera.IsValid()) {
		return nullptr; // カメラなし
	}
	// デバッグカメラ使用中は、カメラを固定したオブジェクトも、デバッグカメラで写す（シーンを自由な視点から確認するため）
	if (cameraMgr_->IsDebugCamera()) {
		return GetDefaultCamera();
	}
	const Camera* fixed = cameraMgr_->GetCamera(camera);
	return fixed ? fixed : GetDefaultCamera(); // 削除済みなら、今のカメラで写す
}

} // namespace Engine
