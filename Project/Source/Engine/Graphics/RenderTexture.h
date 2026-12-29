#pragma once
#include <cstdint>
#include <d3d12.h>
#include <wrl/client.h>

#include "Math/Vector4.h"

namespace Engine {

class SrvManager;

/// <summary>
/// オフスクリーン描画用のテクスチャ（色と深度）。BeginRender〜EndRender の間に描いたものを、テクスチャとして使える。
/// エディタのビューポート（シーンを ImGui のウィンドウに表示する）などに使う
/// </summary>
class RenderTexture {
public:
	/// <summary>
	/// 色のフォーマット（バックバッファの RTV と同じ。パイプラインの RTV の形式に合わせる）
	/// </summary>
	static constexpr DXGI_FORMAT kColorFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;

	/// <summary>
	/// 深度のフォーマット（バックバッファ用の深度と同じ）
	/// </summary>
	static constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;

	RenderTexture() = default;
	~RenderTexture();

	RenderTexture(const RenderTexture&) = delete;
	RenderTexture& operator=(const RenderTexture&) = delete;

	/// <summary>
	/// 色と深度のリソース・RTV・DSV・SRV を作る
	/// </summary>
	/// <param name="device">デバイス</param>
	/// <param name="srvManager">テクスチャとして使うときの SRV の確保元</param>
	/// <param name="width">幅（ピクセル）</param>
	/// <param name="height">高さ（ピクセル）</param>
	/// <param name="clearColor">描き始めに塗りつぶす色</param>
	void Initialize(ID3D12Device* device, SrvManager* srvManager, uint32_t width, uint32_t height, const Vector4& clearColor, uint32_t sampleCount = 1);

	/// <summary>
	/// リソースを解放し、SRV の番号を返却する（GPU が使い終わった後に呼ぶ）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 大きさを変える（SRV の番号はそのまま。ImGui で表示している番号が変わらない）。
	/// 前のリソースを GPU が使い終わってから呼ぶこと（DirectXCommon::WaitIdle）
	/// </summary>
	void Resize(uint32_t width, uint32_t height);

	/// <summary>
	/// 描画先をこのテクスチャにする（テクスチャ → 描画先へのバリア・クリア・RTV / DSV・ビューポート・シザーの設定）
	/// </summary>
	void BeginRender(ID3D12GraphicsCommandList* commandList);

	/// <summary>
	/// 描き終えて、テクスチャとして読める状態に戻す（描画先 → テクスチャへのバリア）。この後、描画先を元に戻す
	/// </summary>
	void EndRender(ID3D12GraphicsCommandList* commandList);

	/// <summary>
	/// テクスチャとして使うときの SRV（ImGui::Image などに渡す）
	/// </summary>
	[[nodiscard]] D3D12_GPU_DESCRIPTOR_HANDLE GetSrvGpuHandle() const { return srvGpuHandle_; }

	[[nodiscard]] uint32_t GetWidth() const { return width_; }
	[[nodiscard]] uint32_t GetHeight() const { return height_; }
	[[nodiscard]] bool IsInitialized() const { return colorResource_ != nullptr; }

private:
	// 色・深度のリソースとビューを作る（SRV は、srvIndex_ の場所に作る）
	void CreateResources(uint32_t width, uint32_t height);

	SrvManager* srvManager_ = nullptr;
	ID3D12Device* device_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> colorResource_;
	Microsoft::WRL::ComPtr<ID3D12Resource> depthResource_;
	Microsoft::WRL::ComPtr<ID3D12Resource> msaaColorResource_; // MSAA で描く色（sampleCount_ > 1 のときだけ。EndRender で colorResource_ にまとめる）
	uint32_t sampleCount_ = 1;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_; // このテクスチャ専用（1個）
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvHeap_; // このテクスチャ専用（1個）

	uint32_t srvIndex_ = 0;
	D3D12_GPU_DESCRIPTOR_HANDLE srvGpuHandle_{};

	uint32_t width_ = 0;
	uint32_t height_ = 0;
	Vector4 clearColor_ = { 0.0f, 0.0f, 0.0f, 1.0f };
	D3D12_VIEWPORT viewport_{};
	D3D12_RECT scissorRect_{};
};

} // namespace Engine
