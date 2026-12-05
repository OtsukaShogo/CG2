#include "Object3d.hlsli"

Texture2D<float32_t4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    float32_t4x4 uvTransform;
    float32_t shininess;
    float32_t rimPower;     // リムライト（輪郭の光）の鋭さ
    float32_t rimStrength;  // リムライトの強さ（0 で、リムライトなし）
    float32_t rimPad;
    float32_t4 rimColor;    // リムライトの色
    float32_t edgeWidth;    // 面の端の光の太さ（画面のピクセル。0 で、端の光なし）
    float32_t3 edgePad;
    float32_t4 edgeColor;   // 面の端の光の色
};

ConstantBuffer<Material> gMaterial : register(b0);

struct DirectionalLight
{
    float32_t4 color;
    float32_t3 direction;
    float32_t intensity;
};

ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

struct Camera
{
    float32_t3 worldPosition;
};

ConstantBuffer<Camera> gCamera : register(b2);

struct PixelShaderOutput
{
    float32_t4 color : SV_TARGET0;
};

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;
    float32_t4 transformedUV = mul(float32_t4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float32_t4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    // テクスチャのアルファが0.5以下（0を含む）の場合、Depth書き込み・色合成を行わずPixelを棄却する
    if (textureColor.a <= 0.5f)
    {
        discard;
    }
    
    if (textureColor.a == 0.0f)
    {
        discard;
    }

    if (gMaterial.enableLighting != 0)
    { // Lightingする場合
        // half lambert
        float NdotL = dot(normalize(input.normal), normalize(-gDirectionalLight.direction));
        float cos = pow(NdotL * 0.5f + 0.5f, 2.0f);
        
        float32_t3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
        float32_t3 reflectLight = reflect(gDirectionalLight.direction, normalize(input.normal));
        float RdotE = dot(reflectLight, toEye);
        float specularPow = pow(saturate(RdotE), gMaterial.shininess);
        
        //拡散反射
        float32_t3 diffuse = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * cos * gDirectionalLight.intensity;
        
        //鏡面反射
        float32_t3 specular = gDirectionalLight.color.rgb * gDirectionalLight.intensity * specularPow * float32_t3(1.0f, 1.0f, 1.0f);
        
        //拡散反射+鏡面反射
        output.color.rgb = diffuse + specular;
        
        //アルファは今まで通り
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else
    { // Lightingしない場合。前回までと同じ演算
        output.color = gMaterial.color * textureColor;
    }

    // 面の端の光: 各面のテクスチャ座標（0〜1）の端に近いところを、線の色で塗る（箱なら、12本の辺が光る線になる）。
    // 端までの距離を、テクスチャ座標の1ピクセルあたりの変化（fwidth）で割って、画面のピクセルに直すので、
    // 細長い面でも、線の太さがそろう。線の両側の1ピクセルで、なめらかにつなぐ
    if (gMaterial.edgeWidth > 0.0f)
    {
        float32_t2 edgeUv = input.texcoord;
        float32_t2 toEdgeUv = min(edgeUv, 1.0f - edgeUv);
        float32_t2 uvPerPixel = max(fwidth(edgeUv), float32_t2(1.0e-5f, 1.0e-5f));
        float32_t2 toEdgePixels = toEdgeUv / uvPerPixel;
        float edgeDistance = min(toEdgePixels.x, toEdgePixels.y);
        float edgeAmount = 1.0f - smoothstep(gMaterial.edgeWidth - 1.0f, gMaterial.edgeWidth + 1.0f, edgeDistance);
        output.color.rgb = lerp(output.color.rgb, gMaterial.edgeColor.rgb, edgeAmount);
    }

    // リムライト（フレネル）: カメラから見て、面が横を向いているところ（輪郭）ほど明るく光らせる
    if (gMaterial.rimStrength > 0.0f)
    {
        float32_t3 rimToEye = normalize(gCamera.worldPosition - input.worldPosition);
        float rimFacing = saturate(dot(normalize(input.normal), rimToEye)); // 正面で1、輪郭で0
        float rim = pow(1.0f - rimFacing, gMaterial.rimPower) * gMaterial.rimStrength;
        output.color.rgb += gMaterial.rimColor.rgb * rim;
    }

    // 合成後のアルファが0の場合もPixelを棄却する
    if (output.color.a == 0.0f)
    {
        discard;
    }

    return output;
}