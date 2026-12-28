#pragma once
#include <d3d12.h>
#include <wrl/client.h>
#include <string>
#include <unordered_map>
#include "BlendMode.h"

struct IDxcBlob;

namespace Engine {

class ShaderManager;

/// <summary>
/// グラフィックスパイプラインステート(PSO)とルートシグネチャの生成・管理を行うクラス
/// </summary>
class PipelineStateManager {
public:
    // PSO名
    static constexpr const char* kObject3D = "Object3D";
    static constexpr const char* kObject3DDoubleSided = "Object3DDoubleSided"; // Object3D の、裏面も描くもの（glTF の doubleSided のマテリアル用）
    static constexpr const char* kSprite   = "Sprite";
    static constexpr const char* kParticle = "Particle";
    static constexpr const char* kDebugLine = "DebugLine";           // デバッグ線（常に手前）
    static constexpr const char* kDebugLineDepth = "DebugLineDepth"; // デバッグ線（深度テストあり）

    /// <summary>
    /// ブレンドモードに応じたブレンドステート設定を作成する
    /// </summary>
    /// <param name="blendMode">ブレンドモード</param>
    /// <returns>対応するブレンドステート設定</returns>
    [[nodiscard]] static D3D12_BLEND_DESC MakeBlendDesc(BlendMode blendMode);

    /// <summary>
    /// 共通ルートシグネチャにおけるルートパラメータのスロット番号
    /// </summary>
    enum class RootParameter : UINT {
        kMaterial         = 0, // PixelShader用CBV (b0)
        kWVP              = 1, // VertexShader用CBV (b0) ※Object3D/Sprite用ルートシグネチャ
        kInstancing       = 1, // VertexShader用SRVテーブル (t0) ※Particle用ルートシグネチャ
        kTexture          = 2, // SRVテーブル (t0)
        kDirectionalLight = 3, // PixelShader用CBV (b1)
        kCamera = 4, // PixelShader用CBV (b2)
    };

    /// <summary>
    /// コンストラクタ
    /// </summary>
    PipelineStateManager();

    /// <summary>
    /// デストラクタ
    /// </summary>
    ~PipelineStateManager();

    /// <summary>
    /// 汎用的なグラフィックスパイプラインを作成してキャッシュする
    /// </summary>
    /// <param name="name">PSOをキャッシュする際の名前</param>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="vsBlob">頂点シェーダーのバイナリ</param>
    /// <param name="psBlob">ピクセルシェーダーのバイナリ</param>
    /// <param name="inputLayout">入力レイアウト</param>
    /// <param name="blendDesc">ブレンドステート設定</param>
    /// <param name="rasterizerDesc">ラスタライザステート設定</param>
    /// <param name="depthStencilDesc">深度ステンシルステート設定</param>
    /// <param name="rtvFormat">レンダーターゲットのフォーマット</param>
    /// <param name="dsvFormat">深度ステンシルのフォーマット</param>
    /// <param name="rootSignature">使用するルートシグネチャ（nullptrの場合は共通のルートシグネチャを使う）</param>
    /// <param name="topologyType">プリミティブの種類（三角形・線など。既定は三角形）</param>
    void CreateGraphicsPipeline(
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
        ID3D12RootSignature* rootSignature = nullptr,
        D3D12_PRIMITIVE_TOPOLOGY_TYPE topologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE);

    /// <summary>
    /// Object3D用のPSOを、全ブレンドモード分作成してキャッシュする
    /// </summary>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="shaderMgr">シェーダーのコンパイルに使用するShaderManager</param>
    void CreateObject3DPipeline(ID3D12Device* device, ShaderManager* shaderMgr);

    /// <summary>
    /// Sprite(2D)用のPSOを、全ブレンドモード分作成してキャッシュする
    /// </summary>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="shaderMgr">シェーダーのコンパイルに使用するShaderManager</param>
    void CreateSpritePipeline(ID3D12Device* device, ShaderManager* shaderMgr);

    /// <summary>
    /// Particle(インスタンシング)用のPSOを、全ブレンドモード分作成してキャッシュする
    /// </summary>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="shaderMgr">シェーダーのコンパイルに使用するShaderManager</param>
    void CreateParticlePipeline(ID3D12Device* device, ShaderManager* shaderMgr);

    /// <summary>
    /// 既に作成済みのPSOを名前から取得する
    /// </summary>
    /// <param name="name">取得するPSOの名前</param>
    /// <returns>該当するPSO（存在しない場合はnullptr）</returns>
    [[nodiscard]] ID3D12PipelineState* GetPipelineState(const std::string& name) const;

    /// <summary>
    /// Object3D の PSO だけを差し替える（ルートシグネチャと、積んだ定数バッファはそのまま）。
    /// 1つのモデルの中で、部分ごとに裏面を描くか・半透明にするかを変えるときに使う
    /// </summary>
    /// <param name="commandList">コマンドリスト</param>
    /// <param name="blendMode">ブレンドモード</param>
    /// <param name="doubleSided">裏面も描くか</param>
    void SetObject3DPipelineState(ID3D12GraphicsCommandList* commandList, BlendMode blendMode, bool doubleSided);

    /// <summary>
    /// 共通のルートシグネチャを取得する
    /// </summary>
    /// <returns>共通ルートシグネチャ</returns>
    [[nodiscard]] ID3D12RootSignature* GetRootSignature() const { return rootSignature_.Get(); }

    /// <summary>
    /// 共通のルートシグネチャを初期化する（最初に一度だけ呼ぶ）
    /// </summary>
    /// <param name="device">D3D12デバイス</param>
    void InitializeRootSignature(ID3D12Device* device);

    /// <summary>
    /// パーティクル用のルートシグネチャを取得する
    /// </summary>
    /// <returns>パーティクル用ルートシグネチャ</returns>
    [[nodiscard]] ID3D12RootSignature* GetParticleRootSignature() const { return particleRootSignature_.Get(); }

    /// <summary>
    /// パーティクル用のルートシグネチャを初期化する（最初に一度だけ呼ぶ）
    /// インスタンシング描画のため、VertexShader用のCBVの代わりにSRVテーブル(StructuredBuffer)を使う
    /// </summary>
    /// <param name="device">D3D12デバイス</param>
    void InitializeParticleRootSignature(ID3D12Device* device);

    /// <summary>
    /// 指定した名前・ブレンドモードのPSOとルートシグネチャをコマンドリストにセットする
    /// </summary>
    /// <param name="commandList">セット対象のコマンドリスト</param>
    /// <param name="name">セットするPSOの名前</param>
    /// <param name="blendMode">セットするブレンドモード</param>
    void SetPipeline(ID3D12GraphicsCommandList* commandList, const std::string& name, BlendMode blendMode);

    /// <summary>
    /// デバッグ線描画用のPSOとルートシグネチャを作成する（Debug/Developmentのみ。ルートシグネチャも作る）
    /// </summary>
    void CreateDebugLinePipeline(ID3D12Device* device, ShaderManager* shaderMgr);

    /// <summary>
    /// シェーダーのファイルを読み直して、パイプラインを作り直す（ホットリロード）。
    /// 先にすべてのシェーダーをコンパイルし、1つでも失敗したら、何も変えずに false を返す（前のパイプラインのまま）。
    /// 古いパイプラインを手放すので、呼ぶ前に GPU の処理が終わるのを待つこと
    /// </summary>
    bool ReloadShaders(ID3D12Device* device, ShaderManager* shaderMgr);

    /// <summary>
    /// デバッグ線描画用のPSOとルートシグネチャをコマンドリストにセットする
    /// </summary>
    /// <param name="depthTest">深度テストをする（モデルの後ろに隠れる）場合はtrue</param>
    void SetDebugLinePipeline(ID3D12GraphicsCommandList* commandList, bool depthTest);

private:
    Microsoft::WRL::ComPtr<ID3D12RootSignature> debugLineRootSignature_;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
    Microsoft::WRL::ComPtr<ID3D12RootSignature> particleRootSignature_;
    std::unordered_map<std::string, Microsoft::WRL::ComPtr<ID3D12PipelineState>> pipelineStates_;
    bool debugLineCreated_ = false; // デバッグ線のパイプラインを作ったか（作り直すときに使う）
    bool replacingPipelines_ = false; // シェーダーの読み直し中か（同じ名前のパイプラインを、作り直して差し替える）
};

} // namespace Engine
