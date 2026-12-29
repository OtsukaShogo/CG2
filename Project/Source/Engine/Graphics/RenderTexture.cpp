#include "RenderTexture.h"
#include <cassert>

#include "SrvManager.h"
#include "Core/D3D12Util.h"

namespace Engine {

namespace {

// リソースの状態を切り替えるバリアを積む
void Transition(ID3D12GraphicsCommandList* commandList, ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after) {
	TransitionResource(commandList, resource, before, after);
}

} // namespace

RenderTexture::~RenderTexture() {
	Finalize();
}

void RenderTexture::Initialize(ID3D12Device* device, SrvManager* srvManager, uint32_t width, uint32_t height, const Vector4& clearColor, uint32_t sampleCount) {
	assert(device && srvManager && width > 0 && height > 0);
	Finalize();

	device_ = device;
	srvManager_ = srvManager;
	sampleCount_ = sampleCount == 0 ? 1 : sampleCount;
	clearColor_ = clearColor;
	srvIndex_ = srvManager_->Allocate(); // SRV の場所は、大きさを変えても同じ
	srvGpuHandle_ = srvManager_->GetGPUDescriptorHandle(srvIndex_);
	CreateResources(width, height);
}

void RenderTexture::Resize(uint32_t width, uint32_t height) {
	if (!IsInitialized() || width == 0 || height == 0 || (width == width_ && height == height_)) {
		return;
	}
	CreateResources(width, height);
}

void RenderTexture::CreateResources(uint32_t width, uint32_t height) {
	ID3D12Device* device = device_;
	width_ = width;
	height_ = height;
	const Vector4& clearColor = clearColor_;

	// 色のリソース（描画先にもテクスチャにもなる。最初はテクスチャとして読める状態にしておく）
	D3D12_RESOURCE_DESC desc{};
	desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	desc.Width = width;
	desc.Height = height;
	desc.DepthOrArraySize = 1;
	desc.MipLevels = 1;
	desc.Format = kColorFormat;
	desc.SampleDesc.Count = 1;
	desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE clearValue{};
	clearValue.Format = kColorFormat;
	clearValue.Color[0] = clearColor.x;
	clearValue.Color[1] = clearColor.y;
	clearValue.Color[2] = clearColor.z;
	clearValue.Color[3] = clearColor.w;

	colorResource_.Reset();
	HRESULT hr = device->CreateCommittedResource(&heapProperties, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clearValue, IID_PPV_ARGS(&colorResource_));
	assert(SUCCEEDED(hr));
	(void)hr;

	// MSAA を使うときは、MSAA の色に描いて、EndRender で colorResource_ にまとめる
	const bool multisample = sampleCount_ > 1;
	msaaColorResource_.Reset();
	if (multisample) {
		const float clear[] = { clearColor.x, clearColor.y, clearColor.z, clearColor.w };
		msaaColorResource_ = CreateMultisampleColorResource(device, width, height, kColorFormat, sampleCount_, clear);
	}

	// RTV（このテクスチャ専用のヒープに1個。MSAA なら、MSAA の色のもの）
	if (!rtvHeap_) {
		rtvHeap_ = CreateDescriptorHeap(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, false);
	}
	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
	rtvDesc.Format = kColorFormat;
	rtvDesc.ViewDimension = multisample ? D3D12_RTV_DIMENSION_TEXTURE2DMS : D3D12_RTV_DIMENSION_TEXTURE2D;
	device->CreateRenderTargetView(multisample ? msaaColorResource_.Get() : colorResource_.Get(), &rtvDesc, rtvHeap_->GetCPUDescriptorHandleForHeapStart());

	// 深度（バックバッファ用とは別に、同じ大きさ・同じ MSAA の数で持つ）
	depthResource_ = CreateDepthStencilTextureResource(device, static_cast<int32_t>(width), static_cast<int32_t>(height), sampleCount_);
	if (!dsvHeap_) {
		dsvHeap_ = CreateDescriptorHeap(device, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, false);
	}
	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = kDepthFormat;
	dsvDesc.ViewDimension = multisample ? D3D12_DSV_DIMENSION_TEXTURE2DMS : D3D12_DSV_DIMENSION_TEXTURE2D;
	device->CreateDepthStencilView(depthResource_.Get(), &dsvDesc, dsvHeap_->GetCPUDescriptorHandleForHeapStart());

	// SRV（テクスチャとして読むとき。いつも同じ場所に作り直す）
	srvManager_->CreateSRVforTexture2D(srvIndex_, colorResource_.Get(), kColorFormat, 1);

	// ビューポート / シザー（テクスチャ全体）
	viewport_.TopLeftX = 0.0f;
	viewport_.TopLeftY = 0.0f;
	viewport_.Width = static_cast<float>(width);
	viewport_.Height = static_cast<float>(height);
	viewport_.MinDepth = 0.0f;
	viewport_.MaxDepth = 1.0f;
	scissorRect_.left = 0;
	scissorRect_.top = 0;
	scissorRect_.right = static_cast<LONG>(width);
	scissorRect_.bottom = static_cast<LONG>(height);
}

void RenderTexture::Finalize() {
	if (!colorResource_) {
		return;
	}
	srvManager_->Free(srvIndex_);
	srvGpuHandle_ = {};
	colorResource_.Reset();
	depthResource_.Reset();
	msaaColorResource_.Reset();
	rtvHeap_.Reset();
	dsvHeap_.Reset();
}

void RenderTexture::BeginRender(ID3D12GraphicsCommandList* commandList) {
	assert(IsInitialized());
	if (sampleCount_ <= 1) {
		Transition(commandList, colorResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	}

	const D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = rtvHeap_->GetCPUDescriptorHandleForHeapStart();
	const D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvHeap_->GetCPUDescriptorHandleForHeapStart();

	const float clearColor[] = { clearColor_.x, clearColor_.y, clearColor_.z, clearColor_.w };
	commandList->ClearRenderTargetView(rtvHandle, clearColor, 0, nullptr);
	commandList->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, nullptr);

	commandList->OMSetRenderTargets(1, &rtvHandle, FALSE, &dsvHandle);
	commandList->RSSetViewports(1, &viewport_);
	commandList->RSSetScissorRects(1, &scissorRect_);
}

void RenderTexture::EndRender(ID3D12GraphicsCommandList* commandList) {
	assert(IsInitialized());
	if (sampleCount_ > 1) {
		// MSAA の色を、1 枚にまとめて、テクスチャとして読める状態にする
		Transition(commandList, msaaColorResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
		Transition(commandList, colorResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RESOLVE_DEST);
		commandList->ResolveSubresource(colorResource_.Get(), 0, msaaColorResource_.Get(), 0, kColorFormat);
		Transition(commandList, colorResource_.Get(), D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
		Transition(commandList, msaaColorResource_.Get(), D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
		return;
	}
	Transition(commandList, colorResource_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

} // namespace Engine
