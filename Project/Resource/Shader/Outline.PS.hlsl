// 頂点シェーダーの出力（Object3dExtra.hlsli の ExtraVertexOutput と同じ並び）
struct ExtraVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 texcoord : TEXCOORD0;
    float32_t coverage : TEXCOORD1;
};

// 輪郭線のピクセルシェーダー（輪郭線の色。光の色を、決めた割合だけ掛ける。細すぎる線は、薄くして後ろと混ぜる）

Texture2D<float32_t4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct OutlineMaterial
{
    float32_t4 color;
    float32_t lightingMix; // 光の色を、どれだけ掛けるか（0〜1）
    float32_t alphaCutoff; // テクスチャのアルファが、この値以下のところを描かない（-1 で、すべて描く）
    float32_t2 pad;
    float32_t4x4 uvTransform;
};
ConstantBuffer<OutlineMaterial> gOutline : register(b0);

struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float32_t intensity;
};
ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

float32_t4 main(ExtraVertexOutput input) : SV_TARGET0
{
    if (gOutline.alphaCutoff >= 0.0f)
    {
        float32_t4 uv = mul(float32_t4(input.texcoord, 0.0f, 1.0f), gOutline.uvTransform);
        if (gTexture.Sample(gSampler, uv.xy).a <= gOutline.alphaCutoff)
        {
            discard;
        }
    }
    float32_t3 light = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
    return float32_t4(gOutline.color.rgb * lerp(float32_t3(1.0f, 1.0f, 1.0f), light, gOutline.lightingMix), input.coverage);
}
