#pragma once
#include<cstddef>
#include<cstdint>
#include <d3d12.h>
#include <wrl/client.h>
#include<string>
#include "Math/Vector4.h"
#include "Math/Matrix4x4.h"
#include "TextureManager.h"
#include "ConstantBufferAllocator.h"

namespace Engine {

/// <summary>
/// マテリアル（色・ライティング有無・UV変換・テクスチャ）を管理するクラス
/// </summary>
class Material {
public:
    /// <summary>
    /// マテリアル用定数バッファのデータ構造
    /// </summary>
    struct ConstantData {
        Vector4   color          = { 1.0f, 1.0f, 1.0f, 1.0f };
        int32_t   enableLighting = 1;
        float     pad[3]         = {};  // float4x4 を 16byte 境界に揃えるためのパディング
        Matrix4x4 uvTransform   = {};
        float     shininess     = 40.0f; // 光沢度（大きいほどハイライトが小さく鋭くなる）
        float     rimPower      = 2.0f;  // リムライト（輪郭の光）の鋭さ（大きいほど、光が輪郭の近くだけに細く出る）
        float     rimStrength   = 0.0f;  // リムライトの強さ（0 で、リムライトなし）
        float     rimPad        = 0.0f;  // Vector4 を 16byte 境界に揃えるためのパディング
        Vector4   rimColor      = { 1.0f, 1.0f, 1.0f, 1.0f }; // リムライトの色
        float     edgeWidth     = 0.0f;  // 面の端の光の太さ（画面のピクセル。0 で、端の光なし）
        float     edgePad[3]    = {};    // Vector4 を 16byte 境界に揃えるためのパディング
        Vector4   edgeColor     = { 1.0f, 1.0f, 1.0f, 1.0f }; // 面の端の光の色
    };
    // シェーダー（Object3d.PS.hlsl の Material）の並びと、同じ位置にあること（HLSL の定数バッファは 16byte 単位で詰める）
    static_assert(offsetof(ConstantData, uvTransform) == 32, "Material の並びが、シェーダーと合わない");
    static_assert(offsetof(ConstantData, shininess) == 96, "Material の並びが、シェーダーと合わない");
    static_assert(offsetof(ConstantData, rimPower) == 100, "Material の並びが、シェーダーと合わない");
    static_assert(offsetof(ConstantData, rimStrength) == 104, "Material の並びが、シェーダーと合わない");
    static_assert(offsetof(ConstantData, rimColor) == 112, "Material の並びが、シェーダーと合わない");
    static_assert(offsetof(ConstantData, edgeWidth) == 128, "Material の並びが、シェーダーと合わない");
    static_assert(offsetof(ConstantData, edgeColor) == 144, "Material の並びが、シェーダーと合わない");

public:
    /// <summary>
    /// コンストラクタ
    /// </summary>
    Material();

    /// <summary>
    /// デストラクタ
    /// </summary>
    ~Material();

    /// <summary>
    /// マテリアルの定数バッファとテクスチャをコマンドリストにバインドする。
    /// 定数バッファはGPUリソースを持たず、描画のたびにアロケータから切り出して書き込む
    /// </summary>
    /// <param name="commandList">バインド先のコマンドリスト</param>
    /// <param name="constantBuffers">定数バッファの切り出し元</param>
    void Bind(ID3D12GraphicsCommandList* commandList, ConstantBufferAllocator& constantBuffers);

    /// <summary>
    /// マテリアルテンプレートファイル(.mtl)を読み込み、テクスチャパスを取得する
    /// </summary>
    /// <param name="directoryPath">ファイルが存在するディレクトリパス</param>
    /// <param name="filename">読み込むファイル名</param>
    /// <returns>ファイルを開けた場合は true（開けない場合はログを出し、テクスチャパスは空のまま）</returns>
    bool LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& filename);

    /// <summary>
    /// 読み込んだテクスチャファイルパスを取得する
    /// </summary>
    /// <returns>テクスチャファイルパス</returns>
    const std::string& GetTextureFilePath() const { return textureFilePath_; }

    /// <summary>
    /// マテリアルの色を設定する
    /// </summary>
    /// <param name="color">設定する色</param>
    void SetColor(const Vector4& color);

    /// <summary>
    /// マテリアルの色を取得する（変更可能）
    /// </summary>
    /// <returns>マテリアルの色</returns>
    Vector4&   GetColor()       { return materialData_.color; }
    [[nodiscard]] const Vector4& GetColor() const { return materialData_.color; }

    /// <summary>
    /// UV変換行列を取得する（変更可能）
    /// </summary>
    /// <returns>UV変換行列</returns>
    Matrix4x4& GetUVTransform() { return materialData_.uvTransform; }

    /// <summary>
    /// ライティングの有効・無効を設定する
    /// </summary>
    /// <param name="enable">ライティングを有効にする場合はtrue</param>
    void SetEnableLighting(bool enable) { materialData_.enableLighting = enable ? 1 : 0; }

    /// <summary>
    /// ライティングが有効か
    /// </summary>
    [[nodiscard]] bool IsLightingEnabled() const { return materialData_.enableLighting != 0; }

    /// <summary>
    /// 光沢度を取得する（変更可能）。大きいほど鏡面反射のハイライトが小さく鋭くなる
    /// </summary>
    /// <returns>光沢度</returns>
    float& GetShininess() { return materialData_.shininess; }
    [[nodiscard]] float GetShininess() const { return materialData_.shininess; }

    /// <summary>
    /// リムライト（輪郭の光）を設定する。カメラから見て、面が横を向いているところ（輪郭）ほど、color で明るく光る。
    /// 球に使うと、中心は陰影、輪郭は光る縁になり、立体感を保ったまま、発光して見える。ライティングの有無に関係なく効く
    /// </summary>
    /// <param name="color">光の色</param>
    /// <param name="strength">強さ（0 で、リムライトなし）</param>
    /// <param name="power">鋭さ（大きいほど、輪郭の近くだけに細く出る）</param>
    void SetRim(const Vector4& color, float strength, float power) {
        materialData_.rimColor = color;
        materialData_.rimStrength = strength;
        materialData_.rimPower = power;
    }

    /// <summary>
    /// 面の端の光を設定する。各面のテクスチャ座標（0〜1）の端に近いところを、color で塗る。
    /// 箱に使うと、12本の辺が光る線になり（三角形の対角線は出ない）、ワイヤーフレームのように見える。
    /// 太さは画面のピクセルで決めるので、細長い面でも、線の太さがそろう。面の内側は、マテリアルの色のまま
    /// （内側を暗い色にすると、骨組みだけが光って見える）。ライティングの有無に関係なく効く。
    /// 側面がつながっている形（円柱・球）は、継ぎ目にも線が出るので、リムライトの方が向く
    /// </summary>
    /// <param name="color">線の色</param>
    /// <param name="widthPixels">線の太さ（画面のピクセル。0 で、端の光なし）</param>
    void SetEdge(const Vector4& color, float widthPixels) {
        materialData_.edgeColor = color;
        materialData_.edgeWidth = widthPixels;
    }

    /// <summary>
    /// テクスチャのGPUディスクリプタハンドルを設定する
    /// </summary>
    /// <param name="handle">設定するGPUディスクリプタハンドル</param>
    void SetTextureHandle(D3D12_GPU_DESCRIPTOR_HANDLE handle) { textureSrvHandleGPU_ = handle; }

    /// <summary>
    /// テクスチャを設定する
    /// </summary>
    /// <param name="texture">設定するテクスチャハンドル</param>
    void SetTexture(const TextureHandle& texture) {
        texture_ = texture;
        textureSrvHandleGPU_ = texture.gpuHandle;
    }

private:
    ConstantData materialData_; // CPU側に持ち、描画時にアロケータへコピーする

    D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU_{};

    std::string   textureFilePath_;
    TextureHandle texture_;
};

} // namespace Engine
