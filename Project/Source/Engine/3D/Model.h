#pragma once
#include <d3d12.h>
#include <memory>
#include <string>
#include <vector>

#include <unordered_map>

#include "Animation/AnimationSet.h"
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

    // ---- 輪郭線（VRM の MToon）----
    GltfOutlineMode outlineMode = GltfOutlineMode::kNone; //!< 太さの決め方（なしなら、ファイルの設定では描かない）
    float outlineWidth = 0.0f;     //!< 太さ（kWorld: メートル、kScreen: 画面の高さに対する割合）
    Vector3 outlineColor = { 0.0f, 0.0f, 0.0f }; //!< 色
    float outlineLightingMix = 1.0f; //!< 光の色を、どれだけ掛けるか

    // ---- 表情（モーフ）----
    int32_t meshIndex = -1;    //!< glTF のメッシュの番号
    std::vector<GltfMorphTarget> morphTargets; //!< 表情の形（頂点と同じ並び。頂点を焼き込んだ部分・morphSource のある部分は空）
    int32_t morphSource = -1;  //!< 頂点と表情の形が、前の部分と同じとき、その部分の番号（表情を付けた頂点を、その部分と共有する。-1 なら自分で持つ）

    // ---- 骨 ----
    int32_t skin = -1;         //!< 骨で動かすときの、スキンの番号（-1 なら、骨で動かさない）
    Vector3 restMin = { 0.0f, 0.0f, 0.0f }; //!< 読み込んだときの姿勢での、大きさの箱
    Vector3 restMax = { 0.0f, 0.0f, 0.0f };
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
    /// 骨（ノード）があるか（Object3d が Animator を作る）
    /// </summary>
    [[nodiscard]] bool HasSkeleton() const { return !nodes_.empty(); }

    /// <summary>
    /// ファイルに入っていたアニメーションの一覧（glTF。OBJ・図形は空）
    /// </summary>
    [[nodiscard]] const std::vector<std::shared_ptr<const AnimationClip>>& GetAnimations() const { return animations_; }

    /// <summary>
    /// 名前でアニメーションを探す（なければ nullptr）
    /// </summary>
    [[nodiscard]] std::shared_ptr<const AnimationClip> FindAnimation(const std::string& name) const;

    /// <summary>
    /// 人型の骨の対応（VRM のとき。ほかは空）
    /// </summary>
    [[nodiscard]] const std::vector<GltfHumanBone>& GetHumanBones() const { return humanBones_; }

    /// <summary>
    /// 揺れもの（VRM のスプリングボーン。髪・スカート・胸など。ないモデルは空）
    /// </summary>
    [[nodiscard]] const SpringBoneData& GetSpringBones() const { return springBones_; }

    /// <summary>
    /// 表情（VRM の happy・aa・blink など。部分と、その表情の形の番号に直したもの）
    /// </summary>
    struct Expression {
        struct Bind {
            size_t part = 0;    //!< GetParts の番号
            size_t target = 0;  //!< その部分の morphTargets の番号
            float weight = 1.0f;
        };
        std::string name;
        bool isBinary = false;
        bool blocksBlink = false;
        bool blocksMouth = false;
        std::vector<Bind> binds;
    };
    [[nodiscard]] const std::vector<Expression>& GetExpressions() const { return expressions_; }

    /// <summary>
    /// 名前で表情を探す（なければ -1）
    /// </summary>
    [[nodiscard]] int32_t FindExpression(const std::string& name) const;

    /// <summary>
    /// 別のファイル（.vrma など）のアニメーションを、このモデルの骨に合わせたもの（set の clips と同じ並び）。
    /// 1度合わせたものは覚えておく（ファイルのパスごと）
    /// </summary>
    [[nodiscard]] const std::vector<std::shared_ptr<const AnimationClip>>& GetClipsFor(const AnimationSet& set) const;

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
    std::vector<std::shared_ptr<const AnimationClip>> animations_;
    std::vector<GltfHumanBone> humanBones_;
    SpringBoneData springBones_;
    std::vector<Expression> expressions_;
    // 別のファイルのアニメーションを、この骨に合わせたもの（ファイルのパスごと。共有のモデルでも、中身が変わらないので const で覚える）
    mutable std::unordered_map<std::string, std::vector<std::shared_ptr<const AnimationClip>>> retargetedClips_;

    // 頂点を囲む箱
    static void ComputeBounds(const std::vector<VertexData>& vertices, Vector3& outMin, Vector3& outMax);
};

} // namespace Engine
