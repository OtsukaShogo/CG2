#include "Object3dCommon.h"
#include <cassert>
#include "CameraManager.h"
#include "Camera.h"
#include "../Graphics/ConstantBufferAllocator.h"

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

	// ライト(b1)とカメラ(b2)は全オブジェクトで同じなので、ここで1度だけセットする
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), light_.GetDirectionalLightAddress(constantBuffers));
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), cameraMgr_->GetActiveCamera()->GetCameraAddress(constantBuffers));
}

D3D12_GPU_VIRTUAL_ADDRESS Object3dCommon::GetLightAddress() const {
	return light_.GetDirectionalLightAddress(*frameContext_->constantBuffers);
}

const Matrix4x4& Object3dCommon::GetViewProjection() const {
	return cameraMgr_->GetViewProjection();
}

} // namespace Engine
