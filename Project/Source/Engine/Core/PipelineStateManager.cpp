#include "PipelineStateManager.h"
#include "DebugUtil.h"
#include "ShaderManager.h"
#include <cassert>
#include<dxcapi.h>

namespace Engine {

namespace {

// POSITION/TEXCOORD/NORMALを持つ標準的な頂点レイアウト（Object3D/Sprite共通）
// D3D12_INPUT_LAYOUT_DESCはポインタで要素配列を参照するため、
// 関数を抜けても参照が有効であるよう静的な配列として保持する
constexpr D3D12_INPUT_ELEMENT_DESC kStandardInputElements[3] = {
	{ "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
};

// 骨で動かす頂点のレイアウト（スロット 0: 標準の頂点、スロット 1: 骨の重みと番号（SkinVertexData））
constexpr D3D12_INPUT_ELEMENT_DESC kSkinnedInputElements[5] = {
	{ "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "WEIGHT",   0, DXGI_FORMAT_R32G32B32A32_FLOAT, 1, 0,  D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	{ "INDEX",    0, DXGI_FORMAT_R16G16B16A16_UINT,  1, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
};

/// <summary>
/// POSITION/TEXCOORD/NORMALを持つ標準的な頂点レイアウトを作成する
/// </summary>
D3D12_INPUT_LAYOUT_DESC MakeStandardInputLayout() {
	D3D12_INPUT_LAYOUT_DESC inputLayout{};
	inputLayout.pInputElementDescs = kStandardInputElements;
	inputLayout.NumElements = _countof(kStandardInputElements);
	return inputLayout;
}

/// <summary>
/// 標準的なラスタライザステート（背面カリング・塗りつぶし）を作成する
/// </summary>
D3D12_RASTERIZER_DESC MakeStandardRasterizerDesc() {
	D3D12_RASTERIZER_DESC rasterDesc{};
	rasterDesc.CullMode = D3D12_CULL_MODE_BACK;
	rasterDesc.FillMode = D3D12_FILL_MODE_SOLID;
	return rasterDesc;
}

/// <summary>
/// PSOをキャッシュする際の名前に、ブレンドモードを表すサフィックスを付加する
/// </summary>
std::string MakePipelineName(const std::string& baseName, BlendMode blendMode) {
	return baseName + "_" + kBlendModeNames[static_cast<size_t>(blendMode)];
}

} // namespace

D3D12_BLEND_DESC PipelineStateManager::MakeBlendDesc(BlendMode blendMode) {
	D3D12_BLEND_DESC blendDesc{};
	// 色（RGB）だけを書き、アルファは書かない（描画先のアルファは、クリアした 1 のまま）。
	// エディタでは、シーンを描いたテクスチャを ImGui がアルファブレンドで表示するので、粒や文字のふちのアルファ（1 未満）が
	// 書き込まれると、そこが透けてウィンドウの背景（暗い色）が見え、黒いふちになってしまう
	blendDesc.RenderTarget[0].RenderTargetWriteMask =
		D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;

	switch (blendMode) {
	case BlendMode::kNone:
		blendDesc.RenderTarget[0].BlendEnable = FALSE;
		break;
	case BlendMode::kNormal:
		// 通常のブレンド（アルファブレンド） : dest*(1-srcA) + src*srcA
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		break;
	case BlendMode::kAdd:
		// 加算 : dest + src*srcA
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		break;
	case BlendMode::kSubtract:
		// 減算 : dest - src*srcA
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_REV_SUBTRACT;
		break;
	case BlendMode::kMultiply:
		// 乗算 : dest*src
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_ZERO;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_SRC_COLOR;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		break;
	case BlendMode::kScreen:
		// スクリーン : dest + src*(1-dest)
		blendDesc.RenderTarget[0].BlendEnable = TRUE;
		blendDesc.RenderTarget[0].SrcBlend = D3D12_BLEND_INV_DEST_COLOR;
		blendDesc.RenderTarget[0].DestBlend = D3D12_BLEND_ONE;
		blendDesc.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
		break;
	default:
		assert(false);
		break;
	}

	blendDesc.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
	blendDesc.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
	blendDesc.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;

	return blendDesc;
}

PipelineStateManager::PipelineStateManager() {}

PipelineStateManager::~PipelineStateManager() {}

void PipelineStateManager::InitializeRootSignature(ID3D12Device* device) {
	if (rootSignature_) return;

	D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
	descriptionRootSignature.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	D3D12_ROOT_PARAMETER rootParameters[6] = {};
	// PixelShader 用 CBV (b0)
	rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[0].Descriptor.ShaderRegister = 0;

	// VertexShader 用 CBV (b1) - 骨の行列（骨で動かすときだけ使う）
	rootParameters[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	rootParameters[5].Descriptor.ShaderRegister = 1;

	// VertexShader 用 CBV (b0)
	rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	rootParameters[1].Descriptor.ShaderRegister = 0;

	// SRV テーブル (t0)
	D3D12_DESCRIPTOR_RANGE descriptorRange{};
	descriptorRange.BaseShaderRegister = 0;
	descriptorRange.NumDescriptors = 1;
	descriptorRange.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	descriptorRange.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[2].DescriptorTable.pDescriptorRanges = &descriptorRange;
	rootParameters[2].DescriptorTable.NumDescriptorRanges = 1;

	// PixelShader 用 CBV (b1) - DirectionalLight
	rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[3].Descriptor.ShaderRegister = 1;

	descriptionRootSignature.pParameters = rootParameters;
	descriptionRootSignature.NumParameters = _countof(rootParameters);

	// PixelShader 用 CBV (b2) - Camera
	rootParameters[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[4].Descriptor.ShaderRegister = 2;
	// Sampler
	D3D12_STATIC_SAMPLER_DESC staticSampler{};
	staticSampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	staticSampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	staticSampler.MaxLOD = D3D12_FLOAT32_MAX;
	staticSampler.ShaderRegister = 0;
	staticSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	descriptionRootSignature.pStaticSamplers = &staticSampler;
	descriptionRootSignature.NumStaticSamplers = 1;

	// シリアライズ
	Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(
		&descriptionRootSignature,
		D3D_ROOT_SIGNATURE_VERSION_1,
		&signatureBlob,
		&errorBlob);
	if (FAILED(hr)) {
		if (errorBlob) {
			DebugUtil::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
		}
		assert(false);
	}

	// RootSignature 作成
	hr = device->CreateRootSignature(
		0,
		signatureBlob->GetBufferPointer(),
		signatureBlob->GetBufferSize(),
		IID_PPV_ARGS(&rootSignature_));
	assert(SUCCEEDED(hr));
}

void PipelineStateManager::InitializeParticleRootSignature(ID3D12Device* device) {
	if (particleRootSignature_) return;

	D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
	descriptionRootSignature.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	D3D12_ROOT_PARAMETER rootParameters[4] = {};
	// PixelShader 用 CBV (b0) - Material
	rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[0].Descriptor.ShaderRegister = 0;

	// インスタンシング用 SRV テーブル (t0) - StructuredBuffer<TransformationMatrix>
	D3D12_DESCRIPTOR_RANGE descriptorRangeForInstancing[1] = {};
	descriptorRangeForInstancing[0].BaseShaderRegister = 0;   // 0から始まる
	descriptorRangeForInstancing[0].NumDescriptors = 1;   // 数は1つ
	descriptorRangeForInstancing[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;   // SRVを使う
	descriptorRangeForInstancing[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;   // DescriptorTableを使う
	rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;   // VertexShaderで使う
	rootParameters[1].DescriptorTable.pDescriptorRanges = descriptorRangeForInstancing;   // Tableの中身の配列を指定
	rootParameters[1].DescriptorTable.NumDescriptorRanges = _countof(descriptorRangeForInstancing);   // Tableで利用する数

	// SRV テーブル (t0) - Texture
	D3D12_DESCRIPTOR_RANGE descriptorRangeForTexture{};
	descriptorRangeForTexture.BaseShaderRegister = 0;
	descriptorRangeForTexture.NumDescriptors = 1;
	descriptorRangeForTexture.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	descriptorRangeForTexture.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[2].DescriptorTable.pDescriptorRanges = &descriptorRangeForTexture;
	rootParameters[2].DescriptorTable.NumDescriptorRanges = 1;

	// PixelShader 用 CBV (b1) - DirectionalLight
	rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[3].Descriptor.ShaderRegister = 1;

	descriptionRootSignature.pParameters = rootParameters;
	descriptionRootSignature.NumParameters = _countof(rootParameters);

	// Sampler
	D3D12_STATIC_SAMPLER_DESC staticSampler{};
	staticSampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	staticSampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	staticSampler.MaxLOD = D3D12_FLOAT32_MAX;
	staticSampler.ShaderRegister = 0;
	staticSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	descriptionRootSignature.pStaticSamplers = &staticSampler;
	descriptionRootSignature.NumStaticSamplers = 1;

	// シリアライズ
	Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(
		&descriptionRootSignature,
		D3D_ROOT_SIGNATURE_VERSION_1,
		&signatureBlob,
		&errorBlob);
	if (FAILED(hr)) {
		if (errorBlob) {
			DebugUtil::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
		}
		assert(false);
	}

	// RootSignature 作成
	hr = device->CreateRootSignature(
		0,
		signatureBlob->GetBufferPointer(),
		signatureBlob->GetBufferSize(),
		IID_PPV_ARGS(&particleRootSignature_));
	assert(SUCCEEDED(hr));
}

void PipelineStateManager::CreateGraphicsPipeline(
	const std::string& name,
	ID3D12Device* device,
	IDxcBlob* vsBlob,
	IDxcBlob* psBlob,
	const D3D12_INPUT_LAYOUT_DESC& inputLayout,
	const D3D12_BLEND_DESC& blendDesc,
	const D3D12_RASTERIZER_DESC& rasterizerDesc,
	const D3D12_DEPTH_STENCIL_DESC& depthStencilDesc,
	DXGI_FORMAT rtvFormat,
	DXGI_FORMAT dsvFormat,
	ID3D12RootSignature* rootSignature,
	D3D12_PRIMITIVE_TOPOLOGY_TYPE topologyType)
{
	// 既にあるなら何もしない（シェーダーの読み直し中は、作り直して差し替える）
	if (!replacingPipelines_ && pipelineStates_.contains(name)) {
		return;
	}

	// rootSignature未指定なら、共通のルートシグネチャを使う（まだなら作る）
	if (!rootSignature) {
		InitializeRootSignature(device);
		rootSignature = rootSignature_.Get();
	}

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature;
	desc.InputLayout = inputLayout;
	desc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
	desc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
	desc.BlendState = blendDesc;
	desc.RasterizerState = rasterizerDesc;
	desc.DepthStencilState = depthStencilDesc;
	desc.DSVFormat = dsvFormat;

	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = rtvFormat;
	desc.SampleDesc.Count = sampleCount_;
	desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	desc.PrimitiveTopologyType = topologyType;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> pso;
	HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pso));
	assert(SUCCEEDED(hr));

	pipelineStates_[name] = pso;
}

ID3D12PipelineState* PipelineStateManager::GetPipelineState(const std::string& name) const {
	auto it = pipelineStates_.find(name);
	if (it == pipelineStates_.end()) {
		return nullptr;
	}
	return it->second.Get();
}

void PipelineStateManager::CreateObject3DPipeline(ID3D12Device* device, ShaderManager* shaderMgr) {
	IDxcBlob* vs = shaderMgr->Compile(L"Resource/Shader/Object3d.VS.hlsl", L"vs_6_0");
	IDxcBlob* ps = shaderMgr->Compile(L"Resource/Shader/Object3d.PS.hlsl", L"ps_6_0");
	IDxcBlob* skinnedVs = shaderMgr->Compile(L"Resource/Shader/SkinnedObject3d.VS.hlsl", L"vs_6_0"); // 骨で動かすもの（ピクセルシェーダーは同じ）
	D3D12_INPUT_LAYOUT_DESC skinnedLayout{};
	skinnedLayout.pInputElementDescs = kSkinnedInputElements;
	skinnedLayout.NumElements = _countof(kSkinnedInputElements);

	D3D12_INPUT_LAYOUT_DESC inputLayout = MakeStandardInputLayout();
	D3D12_RASTERIZER_DESC rasterDesc = MakeStandardRasterizerDesc();

	D3D12_DEPTH_STENCIL_DESC depthDesc{};
	depthDesc.DepthEnable = true;
	depthDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
	depthDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

	for (size_t i = 0; i < static_cast<size_t>(BlendMode::kCountOfBlendMode); ++i) {
		BlendMode blendMode = static_cast<BlendMode>(i);
		CreateGraphicsPipeline(
			MakePipelineName(kObject3D, blendMode),
			device,
			vs,
			ps,
			inputLayout,
			MakeBlendDesc(blendMode),
			rasterDesc,
			depthDesc,
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			DXGI_FORMAT_D24_UNORM_S8_UINT
		);

		// 裏面も描くもの（髪・スカートなど、薄い板で作られたところ用）
		D3D12_RASTERIZER_DESC doubleSidedDesc = rasterDesc;
		doubleSidedDesc.CullMode = D3D12_CULL_MODE_NONE;
		CreateGraphicsPipeline(
			MakePipelineName(kObject3DDoubleSided, blendMode),
			device,
			vs,
			ps,
			inputLayout,
			MakeBlendDesc(blendMode),
			doubleSidedDesc,
			depthDesc,
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			DXGI_FORMAT_D24_UNORM_S8_UINT
		);

		// 骨で動かすもの（GPU スキニング。表だけ・裏面もの 2つ）
		CreateGraphicsPipeline(MakePipelineName(kObject3DSkinned, blendMode), device, skinnedVs, ps, skinnedLayout,
			MakeBlendDesc(blendMode), rasterDesc, depthDesc, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT);
		CreateGraphicsPipeline(MakePipelineName(kObject3DSkinnedDoubleSided, blendMode), device, skinnedVs, ps, skinnedLayout,
			MakeBlendDesc(blendMode), doubleSidedDesc, depthDesc, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT);
	}

	// 輪郭線: 法線の向きにふくらませたものの、裏面だけを描く（表の面に隠れないところが、ふちに見える）。
	// 細すぎる線は、太くして薄く描くので、半透明で混ぜる（ふつうの太さの線は、不透明と同じ）
	IDxcBlob* extraVs = shaderMgr->Compile(L"Resource/Shader/Object3dExtra.VS.hlsl", L"vs_6_0");
	IDxcBlob* skinnedExtraVs = shaderMgr->Compile(L"Resource/Shader/SkinnedObject3dExtra.VS.hlsl", L"vs_6_0");
	IDxcBlob* outlinePs = shaderMgr->Compile(L"Resource/Shader/Outline.PS.hlsl", L"ps_6_0");
	IDxcBlob* shadowPs = shaderMgr->Compile(L"Resource/Shader/Shadow.PS.hlsl", L"ps_6_0");
	D3D12_RASTERIZER_DESC outlineRaster = rasterDesc;
	outlineRaster.CullMode = D3D12_CULL_MODE_FRONT;
	CreateGraphicsPipeline(kObject3DOutline, device, extraVs, outlinePs, inputLayout,
		MakeBlendDesc(BlendMode::kNormal), outlineRaster, depthDesc, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT);
	CreateGraphicsPipeline(kObject3DSkinnedOutline, device, skinnedExtraVs, outlinePs, skinnedLayout,
		MakeBlendDesc(BlendMode::kNormal), outlineRaster, depthDesc, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT);

	// 足元の影: 床に押しつぶした形を、半透明で描く。ステンシルが 0 のところにだけ描いて 1 にするので、
	// 重なったところ（腕と体・2 人の影など）も、濃くならない。深度は書かない（後ろのものを隠さない）
	D3D12_RASTERIZER_DESC shadowRaster = rasterDesc;
	shadowRaster.CullMode = D3D12_CULL_MODE_NONE; // 押しつぶすと、面の向きが裏返ることがある
	D3D12_DEPTH_STENCIL_DESC shadowDepth = depthDesc;
	shadowDepth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	shadowDepth.StencilEnable = TRUE;
	shadowDepth.StencilReadMask = 0xFF;
	shadowDepth.StencilWriteMask = 0xFF;
	shadowDepth.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_EQUAL;
	shadowDepth.FrontFace.StencilPassOp = D3D12_STENCIL_OP_INCR_SAT;
	shadowDepth.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP;
	shadowDepth.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP;
	shadowDepth.BackFace = shadowDepth.FrontFace;
	CreateGraphicsPipeline(kObject3DShadow, device, extraVs, shadowPs, inputLayout,
		MakeBlendDesc(BlendMode::kNormal), shadowRaster, shadowDepth, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT);
	CreateGraphicsPipeline(kObject3DSkinnedShadow, device, skinnedExtraVs, shadowPs, skinnedLayout,
		MakeBlendDesc(BlendMode::kNormal), shadowRaster, shadowDepth, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT);
}

void PipelineStateManager::CreateSpritePipeline(ID3D12Device* device, ShaderManager* shaderMgr) {
	IDxcBlob* vs = shaderMgr->Compile(L"Resource/Shader/Object3d.VS.hlsl", L"vs_6_0");
	IDxcBlob* ps = shaderMgr->Compile(L"Resource/Shader/Sprite.PS.hlsl", L"ps_6_0");

	D3D12_INPUT_LAYOUT_DESC inputLayout = MakeStandardInputLayout();
	D3D12_RASTERIZER_DESC rasterDesc = MakeStandardRasterizerDesc();

	D3D12_DEPTH_STENCIL_DESC depthNone{};
	depthNone.DepthEnable = false;
	depthNone.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	depthNone.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;

	for (size_t i = 0; i < static_cast<size_t>(BlendMode::kCountOfBlendMode); ++i) {
		BlendMode blendMode = static_cast<BlendMode>(i);
		CreateGraphicsPipeline(
			MakePipelineName(kSprite, blendMode),
			device,
			vs,
			ps,
			inputLayout,
			MakeBlendDesc(blendMode),
			rasterDesc,
			depthNone,
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			DXGI_FORMAT_UNKNOWN
		);
	}
}

void PipelineStateManager::CreateParticlePipeline(ID3D12Device* device, ShaderManager* shaderMgr) {
	InitializeParticleRootSignature(device);

	IDxcBlob* vs = shaderMgr->Compile(L"Resource/Shader/Particle.VS.hlsl", L"vs_6_0");
	IDxcBlob* ps = shaderMgr->Compile(L"Resource/Shader/Particle.PS.hlsl", L"ps_6_0");

	D3D12_INPUT_LAYOUT_DESC inputLayout = MakeStandardInputLayout();
	D3D12_RASTERIZER_DESC rasterDesc = MakeStandardRasterizerDesc();
	rasterDesc.CullMode = D3D12_CULL_MODE_NONE; // パーティクルは両面描画

	D3D12_DEPTH_STENCIL_DESC depthDesc{};
	depthDesc.DepthEnable = true;
	depthDesc.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO; // パーティクルは深度を書き込まない（深度テストのみ行う）
	depthDesc.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

	for (size_t i = 0; i < static_cast<size_t>(BlendMode::kCountOfBlendMode); ++i) {
		BlendMode blendMode = static_cast<BlendMode>(i);
		CreateGraphicsPipeline(
			MakePipelineName(kParticle, blendMode),
			device,
			vs,
			ps,
			inputLayout,
			MakeBlendDesc(blendMode),
			rasterDesc,
			depthDesc,
			DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,
			DXGI_FORMAT_D24_UNORM_S8_UINT,
			particleRootSignature_.Get()
		);
	}
}

void PipelineStateManager::CreateDebugLinePipeline(ID3D12Device* device, ShaderManager* shaderMgr) {
	// ルートシグネチャ: VertexShader用CBV (b0) 1つだけ（ビュープロジェクション行列）
	if (!debugLineRootSignature_) {
		D3D12_ROOT_PARAMETER rootParameter{};
		rootParameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
		rootParameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
		rootParameter.Descriptor.ShaderRegister = 0;

		D3D12_ROOT_SIGNATURE_DESC desc{};
		desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
		desc.pParameters = &rootParameter;
		desc.NumParameters = 1;

		Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
		Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
		HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
		if (FAILED(hr)) {
			if (errorBlob) {
				DebugUtil::Log(reinterpret_cast<char*>(errorBlob->GetBufferPointer()));
			}
			assert(false);
		}
		hr = device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(), IID_PPV_ARGS(&debugLineRootSignature_));
		assert(SUCCEEDED(hr));
	}

	IDxcBlob* vs = shaderMgr->Compile(L"Resource/Shader/DebugLine.VS.hlsl", L"vs_6_0");
	IDxcBlob* ps = shaderMgr->Compile(L"Resource/Shader/DebugLine.PS.hlsl", L"ps_6_0");

	// 頂点: 座標(float3) + 色(RGBA8)
	static constexpr D3D12_INPUT_ELEMENT_DESC kInputElements[2] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",    0, DXGI_FORMAT_R8G8B8A8_UNORM,  0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};
	D3D12_INPUT_LAYOUT_DESC inputLayout{};
	inputLayout.pInputElementDescs = kInputElements;
	inputLayout.NumElements = _countof(kInputElements);

	D3D12_RASTERIZER_DESC rasterDesc = MakeStandardRasterizerDesc();
	rasterDesc.CullMode = D3D12_CULL_MODE_NONE;
	// 線のふちのギザギザを減らす（選択の箱・骨・当たり判定・グリッドなど、すべてのデバッグ線）。
	// MSAA の描画先なら、線を細い四角として MSAA で混ぜる。MSAA なしなら、線のふちを半透明にしてなめらかにする
	rasterDesc.MultisampleEnable = sampleCount_ > 1 ? TRUE : FALSE;
	rasterDesc.AntialiasedLineEnable = sampleCount_ > 1 ? FALSE : TRUE;

	// 深度テストあり: モデルの後ろに隠れる。深度は書き込まない
	D3D12_DEPTH_STENCIL_DESC depthTest{};
	depthTest.DepthEnable = true;
	depthTest.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	depthTest.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;

	// 深度テストなし: 常に手前に描く
	D3D12_DEPTH_STENCIL_DESC depthNone{};
	depthNone.DepthEnable = false;
	depthNone.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	depthNone.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;

	// 半透明の色も使えるよう、通常のアルファブレンドで描く
	const D3D12_BLEND_DESC blendDesc = MakeBlendDesc(BlendMode::kNormal);

	CreateGraphicsPipeline(kDebugLineDepth, device, vs, ps, inputLayout, blendDesc, rasterDesc, depthTest,
		DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT, debugLineRootSignature_.Get(), D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE);
	CreateGraphicsPipeline(kDebugLine, device, vs, ps, inputLayout, blendDesc, rasterDesc, depthNone,
		DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_D24_UNORM_S8_UINT, debugLineRootSignature_.Get(), D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE);
	debugLineCreated_ = true;
}

bool PipelineStateManager::ReloadShaders(ID3D12Device* device, ShaderManager* shaderMgr) {
	// 使っているシェーダー（ファイルとプロファイル）。パイプラインを作る関数と合わせる
	struct ShaderSource {
		const wchar_t* path;
		const wchar_t* profile;
		bool debugLine; // デバッグ線のパイプライン用か
	};
	static constexpr ShaderSource kShaders[] = {
		{ L"Resource/Shader/Object3d.VS.hlsl", L"vs_6_0", false },
		{ L"Resource/Shader/SkinnedObject3d.VS.hlsl", L"vs_6_0", false },
		{ L"Resource/Shader/Object3d.PS.hlsl", L"ps_6_0", false },
		{ L"Resource/Shader/Object3dExtra.VS.hlsl", L"vs_6_0", false },
		{ L"Resource/Shader/SkinnedObject3dExtra.VS.hlsl", L"vs_6_0", false },
		{ L"Resource/Shader/Outline.PS.hlsl", L"ps_6_0", false },
		{ L"Resource/Shader/Shadow.PS.hlsl", L"ps_6_0", false },
		{ L"Resource/Shader/Sprite.PS.hlsl", L"ps_6_0", false },
		{ L"Resource/Shader/Particle.VS.hlsl", L"vs_6_0", false },
		{ L"Resource/Shader/Particle.PS.hlsl", L"ps_6_0", false },
		{ L"Resource/Shader/DebugLine.VS.hlsl", L"vs_6_0", true },
		{ L"Resource/Shader/DebugLine.PS.hlsl", L"ps_6_0", true },
	};

	// 先に、すべてコンパイルできるか確かめる（できたものは、キャッシュに残るので、下で作り直すときにそのまま使われる）
	shaderMgr->ClearCache();
	shaderMgr->SetFailSoft(true);
	bool compiled = true;
	for (const ShaderSource& shader : kShaders) {
		if (shader.debugLine && !debugLineCreated_) {
			continue;
		}
		compiled = (shaderMgr->Compile(shader.path, shader.profile) != nullptr) && compiled;
	}
	shaderMgr->SetFailSoft(false);
	if (!compiled) {
		shaderMgr->ClearCache(); // 次に直したときに、もう一度コンパイルし直すように
		return false;
	}

	// 作り直して、前のパイプラインと差し替える（呼ぶ側で、GPU が前のものを使い終わるのを待っている）
	replacingPipelines_ = true;
	CreateObject3DPipeline(device, shaderMgr);
	CreateSpritePipeline(device, shaderMgr);
	CreateParticlePipeline(device, shaderMgr);
	if (debugLineCreated_) {
		CreateDebugLinePipeline(device, shaderMgr);
	}
	replacingPipelines_ = false;
	return true;
}

void PipelineStateManager::SetObject3DPipelineState(ID3D12GraphicsCommandList* commandList, BlendMode blendMode, bool doubleSided, bool skinned) {
	const char* name = skinned
		? (doubleSided ? kObject3DSkinnedDoubleSided : kObject3DSkinned)
		: (doubleSided ? kObject3DDoubleSided : kObject3D);
	auto* pso = GetPipelineState(MakePipelineName(name, blendMode));
	assert(pso != nullptr);
	commandList->SetPipelineState(pso);
}

void PipelineStateManager::SetObject3DExtraPipelineState(ID3D12GraphicsCommandList* commandList, bool shadow, bool skinned) {
	const char* name = shadow
		? (skinned ? kObject3DSkinnedShadow : kObject3DShadow)
		: (skinned ? kObject3DSkinnedOutline : kObject3DOutline);
	auto* pso = GetPipelineState(name);
	assert(pso != nullptr);
	commandList->SetPipelineState(pso);
}

void PipelineStateManager::SetDebugLinePipeline(ID3D12GraphicsCommandList* commandList, bool depthTest) {
	auto* pso = GetPipelineState(depthTest ? kDebugLineDepth : kDebugLine);
	assert(pso != nullptr);
	commandList->SetGraphicsRootSignature(debugLineRootSignature_.Get());
	commandList->SetPipelineState(pso);
}

void PipelineStateManager::SetPipeline(ID3D12GraphicsCommandList* commandList, const std::string& name, BlendMode blendMode) {
	auto* pso = GetPipelineState(MakePipelineName(name, blendMode));
	assert(pso != nullptr);
	ID3D12RootSignature* rootSignature = (name == kParticle) ? particleRootSignature_.Get() : rootSignature_.Get();
	commandList->SetGraphicsRootSignature(rootSignature);
	commandList->SetPipelineState(pso);
}

} // namespace Engine