#include "Object3dExtra.hlsli"

// 輪郭線と足元の影の頂点シェーダー（骨で動かさないもの）

struct VertexShaderInput
{
    float32_t4 position : POSITION0;
    float32_t2 texcoord : TEXCOORD0;
    float32_t3 normal : NORMAL0;
};

ExtraVertexOutput main(VertexShaderInput input)
{
    return ExtraVertex(input.position, input.normal, input.texcoord);
}
