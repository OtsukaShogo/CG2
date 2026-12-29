#include "Object3d.hlsli"

// 輪郭線と足元の影（Object3dExtra.VS.hlsl・SkinnedObject3dExtra.VS.hlsl）で使う、頂点の動かし方。
// 定数バッファの並びは、C++ の Object3dExtraParams と同じ

struct ExtraParams
{
    float32_t4x4 WVP;
    float32_t4x4 World;
    float32_t4x4 ViewProjection;
    float32_t4 vec;    // 影: xyz = 光の向き、w = 影を落とす床の高さ / 輪郭線: x = 画面の高さ（ピクセル）、y = 射影行列の [1][1]、z = いちばん細いときの太さ（ピクセル）
    float32_t4 params; // x = 輪郭線の太さ、y = 1 輪郭線（メートル）・2 輪郭線（画面の割合）・3 影、z = 画面の高さ÷幅（輪郭線）/ 床から浮かせる高さ（影）
};
ConstantBuffer<ExtraParams> gExtraParams : register(b0);

// 輪郭線・影の頂点シェーダーの出力（coverage: 輪郭線の濃さ。細すぎてふくらませた分だけ薄くする）
struct ExtraVertexOutput
{
    float32_t4 position : SV_POSITION;
    float32_t2 texcoord : TEXCOORD0;
    float32_t coverage : TEXCOORD1;
};

ExtraVertexOutput ExtraVertex(float32_t4 localPosition, float32_t3 localNormal, float32_t2 texcoord)
{
    ExtraVertexOutput output;
    output.coverage = 1.0f;
    float32_t3 worldPosition = mul(localPosition, gExtraParams.World).xyz;
    float32_t3 worldNormal = mul(localNormal, (float32_t3x3)gExtraParams.World);
    float normalLength = length(worldNormal);
    worldNormal = normalLength > 1.0e-6f ? worldNormal / normalLength : float32_t3(0.0f, 1.0f, 0.0f);
    float mode = gExtraParams.params.y;

    if (mode < 2.5f)
    { // 輪郭線: 太さが画面で何ピクセルになるかを求め、いちばん細いとき（1 ピクセルほど）より細くなるなら、
      // その太さまでふくらませて、そのぶん薄くする（細すぎる線が、途切れ途切れのギザギザになるのを防ぐ）
        float32_t4 clipPosition = mul(float32_t4(worldPosition, 1.0f), gExtraParams.ViewProjection);
        float screenHeight = gExtraParams.vec.x;
        float minPixels = max(gExtraParams.vec.z, 1.0e-3f);
        float width = gExtraParams.params.x;
        float pixels = mode < 1.5f
            ? width * gExtraParams.vec.y * 0.5f * screenHeight / max(abs(clipPosition.w), 1.0e-4f) // メートル: 遠いほど細い
            : width * screenHeight;                                                                 // 画面の割合: いつも同じ
        float scale = pixels < minPixels ? minPixels / max(pixels, 1.0e-4f) : 1.0f;
        scale = min(scale, 8.0f); // とても遠いときに、ふくらませすぎない（そのぶん、もっと薄くなる）
        output.coverage = saturate(pixels / minPixels);
        width *= scale;
        if (mode < 1.5f)
        { // メートル: 法線の向きに、太さの分だけふくらませる
            worldPosition += worldNormal * width;
            output.position = mul(float32_t4(worldPosition, 1.0f), gExtraParams.ViewProjection);
        }
        else
        { // 画面の割合: 画面の上で、法線の向きに、太さの分だけずらす（遠くても同じ太さ）
            output.position = clipPosition;
            float32_t2 screenNormal = mul(float32_t4(worldNormal, 0.0f), gExtraParams.ViewProjection).xy;
            float screenLength = length(screenNormal);
            if (screenLength > 1.0e-6f)
            {
                screenNormal /= screenLength;
                output.position.xy += screenNormal * float32_t2(gExtraParams.params.z, 1.0f) * width * 2.0f * output.position.w;
            }
        }
    }
    else
    { // 影: 光の向きに、床の高さまで押しつぶす（床より下の頂点は、床の高さに置く）
        float32_t3 light = gExtraParams.vec.xyz;
        light.y = min(light.y, -0.2f); // 光がほとんど横からのときに、影が無限に伸びないように
        float planeY = gExtraParams.vec.w;
        float t = max(worldPosition.y - planeY, 0.0f) / -light.y;
        worldPosition += light * t;
        worldPosition.y = planeY + gExtraParams.params.z;
        output.position = mul(float32_t4(worldPosition, 1.0f), gExtraParams.ViewProjection);
    }
    output.texcoord = texcoord;
    return output;
}
