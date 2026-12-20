#include "SrvManager.h"

#include "Core/D3D12Util.h"
#include "Core/DirectXCommon.h"

#include <Windows.h>
#include <cstdlib>

namespace Engine {

	const uint32_t SrvManager::kMaxSRVCount = 512;

	void SrvManager::Initialize(DirectXCommon* dxCommon) {
		this->directXCommon = dxCommon;

		//ディスクリプタヒープの生成
		descriptorHeap = CreateDescriptorHeap(directXCommon->GetDevice(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kMaxSRVCount, true);
		//ディスクリプタ1個分のサイズを取得して記憶
		descriptorSize = directXCommon->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		//0番から全部の番号を確保できるようにする
		allocator.Initialize(kMaxSRVCount, 0);
	}

	uint32_t SrvManager::Allocate() {
		//上限に達していれば停止
		if (!CanAllocate()) {
			OutputDebugStringA("SrvManager: SRVの上限に達しました\n");
			std::abort();
		}

		//空いている番号を確保して返す（返却済みの番号があれば、それを再利用する）
		return allocator.Allocate();
	}

	void SrvManager::Free(uint32_t srvIndex) {
		allocator.Free(srvIndex);
	}

	bool SrvManager::CanAllocate() const {
		return allocator.GetUsedCount() < allocator.GetCapacity();
	}

	void SrvManager::CreateSRVforTexture2D(uint32_t srvIndex, ID3D12Resource* pResource, DXGI_FORMAT Format, UINT MipLevels) {
		D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
		srvDesc.Format = Format;                                                   // テクスチャのフォーマット
		srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; // RGBAをそのままの順で読む
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;                     // 2Dテクスチャとして扱う
		srvDesc.Texture2D.MipLevels = MipLevels;                                   // 使うミップマップの段数

		directXCommon->GetDevice()->CreateShaderResourceView(pResource, &srvDesc, GetCPUDescriptorHandle(srvIndex));
	}

	void SrvManager::CreateSRVforStructuredBuffer(uint32_t srvIndex, ID3D12Resource* pResource, UINT numElements, UINT structureByteStride, UINT64 firstElement) {
		D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
		srvDesc.Format = DXGI_FORMAT_UNKNOWN;                                      // 構造体のレイアウトは自由なのでフォーマットは指定しない
		srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srvDesc.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;                        // TextureではなくBufferとして扱う
		srvDesc.Buffer.FirstElement = firstElement;                                // 何番目の要素から参照するか
		srvDesc.Buffer.NumElements = numElements;                                  // 要素数
		srvDesc.Buffer.StructureByteStride = structureByteStride;                  // 1要素のサイズ（sizeof(構造体)）
		srvDesc.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_NONE;

		directXCommon->GetDevice()->CreateShaderResourceView(pResource, &srvDesc, GetCPUDescriptorHandle(srvIndex));
	}

	void SrvManager::PreDraw(){
		//描画用のDescreptorHeapの設定
		ID3D12DescriptorHeap* descriptorHeaps[] = { descriptorHeap.Get() };
		directXCommon->GetCommandList()->SetDescriptorHeaps(1, descriptorHeaps);

	}

	void SrvManager::SetGraphicsRootDescriptorTable(UINT RootParameterIndex, uint32_t srvIndex){
		directXCommon->GetCommandList()->SetGraphicsRootDescriptorTable(RootParameterIndex, GetGPUDescriptorHandle(srvIndex));
	}

}