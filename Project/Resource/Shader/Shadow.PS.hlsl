// 頂点シェーダーの出力（Object3dExtra.hlsli の ExtraVertexOutput と同じ並び）
struct ExtraVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 texcoord : TEXCOORD0;
    float32_t coverage : TEXCOORD1;
};

// 足元の影のピクセルシェーダー（影の色。重なったところが濃くならないよう、パイプラインのステンシルで 1 回だけ描く）

struct ShadowMaterial
{
    float32_t4 color;
};
ConstantBuffer<ShadowMaterial> gShadow : register(b0);

float32_t4 main(ExtraVertexOutput input) : SV_TARGET0
{
    return gShadow.color;
}
