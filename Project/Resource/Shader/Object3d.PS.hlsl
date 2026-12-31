#include "Object3d.hlsli"

Texture2D<float32_t4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct Material
{
    float32_t4 color;
    int32_t enableLighting;
    float32_t alphaCutoff;  // テクスチャのアルファが、この値以下のところを描かない（-1 で、すべて描く）
    float32_t4x4 uvTransform;
    float32_t shininess;
    float32_t rimPower;     // リムライト（輪郭の光）の鋭さ
    float32_t rimStrength;  // リムライトの強さ（0 で、リムライトなし）
    float32_t specularStrength; // 鏡面反射（ハイライト）の強さ（0 で、ハイライトなし）
    float32_t4 rimColor;    // リムライトの色
    float32_t edgeWidth;    // 面の端の光の太さ（画面のピクセル。0 で、端の光なし）
    float32_t3 edgePad;
    float32_t4 edgeColor;   // 面の端の光の色
    float32_t4 shadeColor;  // トゥーンの影の色
    float32_t toonShadeMin; // トゥーン: 光の当たり方（-1〜1）がこれ以下なら、影の色
    float32_t toonShadeMax; // トゥーン: 光の当たり方がこれ以上なら、明るい色
    int32_t toonEnabled;    // 1 なら、トゥーンの陰影で描く
    int32_t toonShadeTexture; // 1 なら、影の色にテクスチャの色を掛ける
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

PixelShaderOutput main(VertexShaderOutput input, bool isFrontFace : SV_IsFrontFace)
{
    PixelShaderOutput output;
    // 裏面も描く部分（髪・スカートなど）は、裏側から見たとき、法線を裏返して、光の当たり方を表と同じにする
    input.normal = isFrontFace ? input.normal : -input.normal;
    float32_t4 transformedUV = mul(float32_t4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float32_t4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    // テクスチャのアルファが alphaCutoff 以下（初期値 0.5）の場合、Depth書き込み・色合成を行わずPixelを棄却する
    if (textureColor.a <= gMaterial.alphaCutoff)
    {
        discard;
    }

    if (gMaterial.enableLighting != 0 && gMaterial.toonEnabled != 0)
    { // トゥーン（VRM の MToon に近い描き方）: 光の当たり方で、明るい色と影の色を切り替える（境目はなめらかに）
        float NdotL = dot(normalize(input.normal), normalize(-gDirectionalLight.direction));
        float shading = saturate((NdotL - gMaterial.toonShadeMin) / max(gMaterial.toonShadeMax - gMaterial.toonShadeMin, 1.0e-4f));
        float32_t3 litColor = gMaterial.color.rgb * textureColor.rgb;
        float32_t3 shadeRgb = gMaterial.shadeColor.rgb * (gMaterial.toonShadeTexture != 0 ? textureColor.rgb : float32_t3(1.0f, 1.0f, 1.0f));
        output.color.rgb = lerp(shadeRgb, litColor, shading) * gDirectionalLight.color.rgb * gDirectionalLight.intensity;
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else if (gMaterial.enableLighting != 0)
    { // Lightingする場合
        // half lambert
        float NdotL = dot(normalize(input.normal), normalize(-gDirectionalLight.direction));
        float cos = pow(NdotL * 0.5f + 0.5f, 2.0f);
        
        float32_t3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
        float32_t3 halfVector = normalize(-normalize(gDirectionalLight.direction) + toEye);
        float NdotH = dot(normalize(input.normal), halfVector);
        float specularPow = pow(saturate(NdotH), gMaterial.shininess);
        
        //拡散反射
        float32_t3 diffuse = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * cos * gDirectionalLight.intensity;
        
        //鏡面反射
        float32_t3 specular = gDirectionalLight.color.rgb * gDirectionalLight.intensity * specularPow * gMaterial.specularStrength;
        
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

    // 合成後のアルファが0の場合もPixelを棄却する（alphaCutoff が負 = 不透明として描くときは、アルファを使わない）
    if (output.color.a == 0.0f && gMaterial.alphaCutoff >= 0.0f)
    {
        discard;
    }

    return output;
}