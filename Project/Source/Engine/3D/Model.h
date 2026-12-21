#pragma once
#include <d3d12.h>
#include <memory>
#include <string>

#include "Graphics/Mesh.h"
#include "Graphics/TextureManager.h"

namespace Engine {

/// <summary>
/// 複数のObject3d（3Dオブジェクト）で共有される、モデル1種類分の描画データ（メッシュ・テクスチャ）。
/// ModelManagerがパス・図形の種類ごとに1つだけ作り、Object3dはshared_ptrでこれを参照する。
/// </summary>
class Model {
public:
    Model() = default;
    ~Model() = default;

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    /// <summary>
    /// objファイルを読み込んでモデルデータを生成する。
    /// 読み込めなかった場合はログを出し、球のモデルで代用する（nullptrは返さない）。
    /// mtllib やテクスチャの指定がないobjは、白テクスチャで描画する
    /// </summary>
    /// <param name="directoryPath">objファイルが存在するディレクトリパス</param>
    /// <param name="filename">読み込むobjファイル名</param>
    /// <param name="device">D3D12デバイス（メッシュの頂点バッファ作成に使う）</param>
    /// <param name="textureManager">mtlで指定されたテクスチャの読み込みに使う</param>
    /// <returns>生成したモデルデータ</returns>
    [[nodiscard]] static std::shared_ptr<Model> CreateFromObj(
        const std::string& directoryPath,
        const std::string& filename,
        ID3D12Device* device,
        TextureManager* textureManager);

    /// <summary>
    /// 球メッシュのモデルデータを生成する（白テクスチャ）
    /// </summary>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="textureManager">白テクスチャの取得に使う</param>
    /// <returns>生成したモデルデータ</returns>
    [[nodiscard]] static std::shared_ptr<Model> CreateSphere(ID3D12Device* device, const TextureManager* textureManager);

    /// <summary>
    /// 基本図形（立方体・板・円柱など）のモデルデータを生成する（基準サイズ。白テクスチャ）。
    /// 大きさはObject3dのスケールで変える
    /// </summary>
    /// <param name="type">図形の種類</param>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="textureManager">白テクスチャの取得に使う</param>
    [[nodiscard]] static std::shared_ptr<Model> CreatePrimitive(PrimitiveType type, ID3D12Device* device, const TextureManager* textureManager);

    /// <summary>
    /// メッシュを取得する
    /// </summary>
    /// <returns>メッシュ</returns>
    const Mesh& GetMesh() const { return mesh_; }

    /// <summary>
    /// テクスチャハンドルを取得する
    /// </summary>
    /// <returns>テクスチャハンドル</returns>
    const TextureHandle& GetTexture() const { return texture_; }

private:
    Mesh mesh_;
    TextureHandle texture_;
};

} // namespace Engine
