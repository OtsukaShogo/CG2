#include "Object3dExtra.hlsli"

// 輪郭線と足元の影の頂点シェーダー（骨で動かすもの。SkinnedObject3d.VS.hlsl と同じく骨で動かしてから）

struct SkinPalette
{
    float32_t4x4 matrices[256];
};
ConstantBuffer<SkinPalette> gSkinPalette : register(b1);

struct VertexShaderInput
{
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal : NORMAL0;
    float32_t4 weight : WEIGHT0;
    uint32_t4 index : INDEX0;
};

ExtraVertexOutput main(VertexShaderInput input)
{
    float32_t4 skinnedPosition = float32_t4(0.0f, 0.0f, 0.0f, 0.0f);
    float32_t3 skinnedNormal = float32_t3(0.0f, 0.0f, 0.0f);
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        float32_t4x4 m = gSkinPalette.matrices[input.index[i]];
        skinnedPosition += mul(input.position, m) * input.weight[i];
        skinnedNormal += mul(input.normal, (float32_t3x3)m) * input.weight[i];
    }
    skinnedPosition.w = 1.0f;
    return ExtraVertex(skinnedPosition, skinnedNormal, input.texcoord);
}
