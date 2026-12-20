#pragma once
#include <cstdint>
#include <d3d12.h>
#include <wrl/client.h>

#include "DescriptorAllocator.h"

namespace Engine {

	class DirectXCommon;

	/// <summary>
	/// SRV管理（SRV用ディスクリプタヒープと、ヒープ内の番号の確保・返却）。
	/// テクスチャ・StructuredBuffer・ImGui など、SRVの番号はすべてここから確保する
	/// </summary>
	class SrvManager
	{
	public:
		//初期化
		void Initialize(DirectXCommon* dxCommon);

		//SRVの番号を1つ確保する（返却済みの番号があれば再利用する。上限に達していれば停止する）
		uint32_t Allocate();
		//確保した番号を返却して、再利用できるようにする（GPUが使用中でないことは、呼び出し側が保証する）
		void Free(uint32_t srvIndex);
		//まだ確保できる空きがあれば true
		bool CanAllocate() const;
		//確保中の番号の数（リーク確認用）
		uint32_t GetUsedCount() const { return allocator.GetUsedCount(); }

		//SRV生成(テクスチャ用)
		void CreateSRVforTexture2D(uint32_t srvIndex, ID3D12Resource* pResource, DXGI_FORMAT Format, UINT MipLevels);
		//SRV生成(Structured Buffer用)。firstElement を指定すると、バッファの途中の要素から参照する
		void CreateSRVforStructuredBuffer(uint32_t srvIndex, ID3D12Resource* pResource, UINT numElements, UINT structureByteStride, UINT64 firstElement = 0);

		//描画前処理（SRV用ディスクリプタヒープをコマンドリストにセットする）
		void PreDraw();

		D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(uint32_t index){
			D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = descriptorHeap->GetCPUDescriptorHandleForHeapStart();
			handleCPU.ptr += (descriptorSize * index);
			return handleCPU;
		}

		D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(uint32_t index) {
			D3D12_GPU_DESCRIPTOR_HANDLE handleGPU = descriptorHeap->GetGPUDescriptorHandleForHeapStart();
			handleGPU.ptr += (descriptorSize * index);
			return handleGPU;
		}

		//SRV用ディスクリプタヒープの取得（ImGui など、ヒープそのものが必要な場合に使う）
		ID3D12DescriptorHeap* GetDescriptorHeap() const { return descriptorHeap.Get(); }

		void SetGraphicsRootDescriptorTable(UINT RootParameterIndex, uint32_t srvIndex);

	private:
		DirectXCommon* directXCommon = nullptr;

		//最大SRV数(最大テクスチャ枚数)
		static const uint32_t kMaxSRVCount;
		//SRV用のディスクリプタサイズ
		uint32_t descriptorSize = 0;
		//SRV用ディスクリプタヒープ
		Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> descriptorHeap;

		//番号の確保・返却（返却された番号は再利用する）
		DescriptorAllocator allocator;
	};

}
