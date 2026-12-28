#include "Object3dCommon.h"
#include <cassert>
#include "CameraManager.h"
#include "Camera.h"
#include "Graphics/ConstantBufferAllocator.h"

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

	// ライト(b1)とデフォルトカメラ(b2)は、ほとんどのオブジェクトで同じなので、ここで1度だけセットする
	// （別のカメラを設定した Object3d は、描くときだけ差し替える）
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), light_.GetDirectionalLightAddress(constantBuffers));
	defaultCameraAddress_ = GetDefaultCamera()->GetCameraAddress(constantBuffers);
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), defaultCameraAddress_);
}

void Object3dCommon::SetPartPipeline(bool doubleSided, bool alphaBlend) {
	const BlendMode blendMode = (alphaBlend && blendMode_ == BlendMode::kNone) ? BlendMode::kNormal : blendMode_;
	if (blendMode == boundBlendMode_ && doubleSided == boundDoubleSided_) {
		return; // 同じなら、積み直さない
	}
	psoMgr_->SetObject3DPipelineState(frameContext_->commandList, blendMode, doubleSided);
	boundBlendMode_ = blendMode;
	boundDoubleSided_ = doubleSided;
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
