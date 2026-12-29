#include "Object3d.hlsli"

// 骨で動かす（GPU スキニング）3D オブジェクトの頂点シェーダー。
// 頂点を、4 本までの骨の行列（バインドポーズの逆行列 × 骨のワールド行列）で動かしてから、Object3d.VS.hlsl と同じ計算をする

struct TransformationMatrix
{
    float32_t4x4 WVP;
    float32_t4x4 World;
};
ConstantBuffer<TransformationMatrix> gTransformationMatrix : register(b0);

// 骨の行列（スキンの joints の並び。C++ の PipelineStateManager::kMaxSkinJoints と同じ数）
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

VertexShaderOutput main(VertexShaderInput input)
{
    // 骨ごとに動かした位置・法線を、重みで混ぜる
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

    VertexShaderOutput output;
    output.position = mul(skinnedPosition, gTransformationMatrix.WVP);
    output.texcoord = input.texcoord;
    output.normal = normalize(mul(normalize(skinnedNormal), (float32_t3x3)gTransformationMatrix.World));
    output.worldPosition = mul(skinnedPosition, gTransformationMatrix.World).xyz;
    return output;
}
