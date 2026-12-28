#pragma once
#include <d3d12.h>
#include <memory>
#include <string>
#include <vector>

#include "Asset/GltfLoader.h"
#include "Graphics/Mesh.h"
#include "Graphics/TextureManager.h"
#include "Math/Vector4.h"

namespace Engine {

/// <summary>
/// モデルの部分（glTF の primitive 1 つ分）。部分ごとに、テクスチャ・色・透明の扱い・裏面を描くかが違う
/// </summary>
struct ModelPart {
    std::string name;          //!< メッシュの名前
    std::string materialName;  //!< マテリアルの名前
    Mesh mesh;
    TextureHandle texture;     //!< 基本の色のテクスチャ（なければ白）
    Vector4 color = { 1.0f, 1.0f, 1.0f, 1.0f }; //!< 基本の色（Object3d の色に掛ける）
    float alphaCutoff = -1.0f; //!< テクスチャのアルファが、この値以下のところを描かない（-1 で、すべて描く）
    float specularStrength = 1.0f; //!< ハイライトの強さ（Object3d の値に掛ける）
    bool doubleSided = false;  //!< 裏面も描くか
    bool alphaBlend = false;   //!< 半透明として、後ろと混ぜるか（不透明な部分のあとに描く）
    bool unlit = false;        //!< 光の影響を受けない

    // ---- トゥーンの陰影（VRM の MToon）----
    bool toon = false;         //!< トゥーンで描くか（光の当たり方で、明るい色と影の色を切り替える）
    Vector4 shadeColor = { 1.0f, 1.0f, 1.0f, 1.0f }; //!< 影の色
    bool shadeUsesTexture = true; //!< 影の色に、テクスチャの色を掛けるか
    float toonShadeMin = 0.0f; //!< 光の当たり方（-1〜1）がこれ以下なら、影の色
    float toonShadeMax = 0.1f; //!< 光の当たり方がこれ以上なら、明るい色
};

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
    /// glTF（.gltf / .glb / .vrm）を読み込んでモデルデータを生成する。
    /// メッシュ・マテリアルごとに部分（ModelPart）を作り、中に入っている画像もテクスチャにする。
    /// 骨（スキン）があるものは、読み込んだときの姿勢で描く（アニメーションはまだしない）。
    /// 読み込めなかった場合はログを出し、球のモデルで代用する（nullptrは返さない）
    /// </summary>
    /// <param name="filePath">glTF のファイルのパス（UTF-8）</param>
    /// <param name="device">D3D12デバイス</param>
    /// <param name="textureManager">テクスチャの読み込みに使う</param>
    /// <returns>生成したモデルデータ</returns>
    [[nodiscard]] static std::shared_ptr<Model> CreateFromGltf(
        const std::string& filePath,
        ID3D12Device* device,
        TextureManager* textureManager);

    /// <summary>
    /// 部分に分かれたモデル（glTF）か。部分に分かれたモデルは、Object3d が部分ごとに描く
    /// </summary>
    [[nodiscard]] bool HasParts() const { return !parts_.empty(); }

    /// <summary>
    /// トゥーンで描く部分（VRM の MToon）があるか
    /// </summary>
    [[nodiscard]] bool HasToonParts() const;

    /// <summary>
    /// 部分の一覧（描く順。不透明なものが先、半透明なものが後）
    /// </summary>
    [[nodiscard]] const std::vector<std::unique_ptr<ModelPart>>& GetParts() const { return parts_; }

    /// <summary>
    /// モデル全体の、ローカル座標での大きさ（すべての部分を囲む箱）
    /// </summary>
    /// <returns>頂点がなければ false</returns>
    bool ComputeLocalBounds(Vector3& outMin, Vector3& outMax) const;

    /// <summary>
    /// 三角形の数
    /// </summary>
    [[nodiscard]] size_t GetTriangleCount() const;

    /// <summary>
    /// glTF のノード（骨）の一覧（読み込んだときの姿勢。あとでアニメーションに使う。OBJ・図形は空）
    /// </summary>
    [[nodiscard]] const std::vector<GltfNode>& GetNodes() const { return nodes_; }

    /// <summary>
    /// glTF のスキン（どの骨で動かすか）の一覧（OBJ・図形は空）
    /// </summary>
    [[nodiscard]] const std::vector<GltfSkin>& GetSkins() const { return skins_; }

    /// <summary>
    /// メッシュを取得する
    /// </summary>
    /// <returns>メッシュ</returns>
    /// （部分に分かれたモデルは、最初の部分のメッシュ。パーティクルなど、1つのメッシュで描くところ用）
    const Mesh& GetMesh() const { return parts_.empty() ? mesh_ : parts_.front()->mesh; }

    /// <summary>
    /// テクスチャハンドルを取得する
    /// </summary>
    /// <returns>テクスチャハンドル</returns>
    const TextureHandle& GetTexture() const { return texture_; }

private:
    Mesh mesh_;
    TextureHandle texture_;
    std::vector<std::unique_ptr<ModelPart>> parts_; // glTF の部分（OBJ・図形は空）
    std::vector<GltfNode> nodes_;
    std::vector<GltfSkin> skins_;
};

} // namespace Engine
