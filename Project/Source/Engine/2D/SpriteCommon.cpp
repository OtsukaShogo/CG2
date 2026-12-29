#include "SpriteCommon.h"
#include <cassert>
#include "Math/TransformMatrix.h"

namespace Engine {

void SpriteCommon::Initialize(
	ID3D12Device* device,
	std::shared_ptr<const FrameContext> frameContext,
	PipelineStateManager* psoMgr,
	float screenWidth, float screenHeight,
	const TextureHandle& defaultTexture) {
	assert(device != nullptr);
	assert(frameContext != nullptr);
	assert(psoMgr != nullptr);

	frameContext_ = std::move(frameContext);
	psoMgr_ = psoMgr;
	defaultTexture_ = defaultTexture;

	// 全スプライトで共有する1x1の四角形
	quad_ = std::make_unique<Mesh>();
	quad_->CreateRect(1.0f, 1.0f);
	quad_->Upload(device);

	// 2D用の正射影行列（左上が(0,0)、右下が(画面幅,画面高さ)）
	viewProjection_ = MakeOrthographicMatrix(0.0f, 0.0f, screenWidth, screenHeight, 0.0f, 100.0f);
}

void SpriteCommon::Finalize() {
	quad_.reset();
	frameContext_.reset();
	psoMgr_ = nullptr;
}

void SpriteCommon::PreDraw(BlendMode blendMode) {
	if (beforePreDraw_) {
		beforePreDraw_();
	}
	psoMgr_->SetPipeline(frameContext_->commandList, PipelineStateManager::kSprite, blendMode);
}

} // namespace Engine
