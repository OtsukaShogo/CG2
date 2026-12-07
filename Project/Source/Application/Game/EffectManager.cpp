#include "EffectManager.h"
#include "FeedbackSpec.h"
#include "../../Engine/3D/CameraManager.h"
#include "../../Engine/Core/Framework.h"
#include "../../Engine/Asset/ModelManager.h"

using namespace Engine;

namespace Shooter {

namespace {

// 同時に存在できる粒の最大数。撃破の爆発が重なっても、足りる量
constexpr uint32_t kParticleCapacity = 2048;

} // namespace

void EffectManager::Initialize(Framework* framework) {
	AssetFactory* assetFactory = framework->GetAssetFactory();
	DirectXCommon* dx = framework->GetDirectX();

	quad_ = ModelManager::GetInstance()->LoadModel("Resource/plane.obj");
	texture_ = assetFactory->LoadTexture("Resource/circle.png");

	particles_.Initialize(dx->GetDevice(), dx->GetSrvDescriptorHeap(), dx->GetDescriptorSizeSRV(), kParticleCapacity);
	particles_.SetModel(quad_);
	particles_.SetTextureHandle(texture_.gpuHandle);
}

void EffectManager::Handle(const FeedbackEvent& event) {
	const FeedbackSpec spec = GetFeedbackSpec(event.type);
	if (spec.effect == EffectId::kNone) {
		return;
	}
	EffectBurst burst = MakeBurst(spec.effect, event.direction, event.level);
	burst.sizeMin *= event.scale; // 弾の周りの光は、弾の大きさに合わせる
	burst.sizeMax *= event.scale;
	particles_.EmitBurst(burst, event.position);
}

void EffectManager::Update(Framework* framework, float deltaTime) {
	CameraManager* cameraMgr = framework->GetCameraManager();
	particles_.Update(cameraMgr->GetViewProjection(), cameraMgr->GetRotateMatrix(), deltaTime, framework->GetDirectX()->GetFrameContext()->frameIndex);
}

void EffectManager::Draw(Framework* framework, ID3D12GraphicsCommandList* commandList, ConstantBufferAllocator& constantBuffers) {
	// 火花や爆発は、重なるほど明るくなる加算ブレンドで描く
	framework->GetPipelineStateManager()->SetPipeline(commandList, PipelineStateManager::kParticle, BlendMode::kAdd);
	// 平行光源はパイプラインの切り替えで失われるので、3Dオブジェクトと同じライトをセットし直す
	commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), framework->GetObject3dCommon()->GetLightAddress());
	particles_.Draw(commandList, constantBuffers);
}

} // namespace Shooter
