#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Graphics/PrimitiveMesh.h"
#include "Math/Matrix4x4.h"
#include "Math/Quaternion.h"
#include "Math/Vector3.h"
#include "Math/Vector4.h"

namespace Engine {

/// <summary>
/// glTF のマテリアルの、透明の扱い方
/// </summary>
enum class GltfAlphaMode {
	kOpaque, //!< 不透明（アルファは使わない）
	kMask,   //!< アルファが alphaCutoff より小さいところを描かない（髪の毛先など）
	kBlend,  //!< 半透明として、後ろと混ぜる
};

/// <summary>
/// glTF の画像。ファイルの中に入っている（GLB・data URI）場合は data に、別ファイルの場合は filePath に入る
/// </summary>
struct GltfImage {
	std::string name;
	std::string filePath;      //!< 別ファイルの画像のパス（UTF-8。glTF ファイルのフォルダからのパスにしたもの）。中に入っている場合は空
	std::vector<uint8_t> data; //!< ファイルの中に入っている画像のバイト列（PNG・JPEG など）
	std::string mimeType;      //!< "image/png" など（書かれていなければ空）
};

/// <summary>
/// glTF のマテリアル（このエンジンで使う項目だけ）
/// </summary>
struct GltfMaterial {
	std::string name;
	Vector4 baseColor = { 1.0f, 1.0f, 1.0f, 1.0f }; //!< 基本の色（テクスチャの色に掛ける。リニアの値）
	int32_t baseColorImage = -1;                   //!< 基本の色のテクスチャの画像番号（images の番号。なければ -1）
	GltfAlphaMode alphaMode = GltfAlphaMode::kOpaque;
	float alphaCutoff = 0.5f;                      //!< kMask のときの境目
	bool doubleSided = false;                      //!< 裏面も描くか
	float roughness = 1.0f;                        //!< 表面の粗さ（0: つるつる 〜 1: ざらざら）。ハイライトの強さに使う
	bool unlit = false;                            //!< 光の影響を受けない（KHR_materials_unlit）

	// ---- VRM の MToon（アニメ調の陰影）。toon が false なら、ほかの値は使わない ----
	bool toon = false;                             //!< MToon のマテリアルか
	Vector3 shadeColor = { 1.0f, 1.0f, 1.0f };     //!< 影の色（リニアの値。テクスチャの色に掛ける）
	bool shadeUsesTexture = true;                  //!< 影の色に、基本の色のテクスチャを掛けるか
	float toonShadeMin = 0.0f;                     //!< 光の当たり方（-1〜1）がこれ以下なら、すべて影の色
	float toonShadeMax = 0.1f;                     //!< 光の当たり方がこれ以上なら、すべて明るい色（間はなめらかにつなぐ）
};

/// <summary>
/// glTF のノード（骨や、メッシュを置く場所）。座標は、このエンジンの座標（左手系）に直したもの
/// </summary>
struct GltfNode {
	std::string name;
	int32_t parent = -1;            //!< 親のノード番号（なければ -1）
	std::vector<int32_t> children;  //!< 子のノード番号
	Vector3 translate = { 0.0f, 0.0f, 0.0f };
	Quaternion rotate;              //!< 回転（何もなければ、回転なし）
	Vector3 scale = { 1.0f, 1.0f, 1.0f };
	Matrix4x4 localMatrix = MakeIdentity4x4(); //!< 親から見た変換（translate・rotate・scale か、ファイルの matrix から作ったもの）
	Matrix4x4 worldMatrix = MakeIdentity4x4(); //!< モデルの原点から見た変換（読み込んだときの姿勢）
	int32_t mesh = -1;              //!< このノードに付いているメッシュの番号（なければ -1）
	int32_t skin = -1;              //!< このノードのメッシュが使うスキンの番号（なければ -1）
};

/// <summary>
/// glTF のスキン（メッシュを、どの骨で動かすか）
/// </summary>
struct GltfSkin {
	std::string name;
	std::vector<int32_t> joints;                 //!< 骨として使うノードの番号（頂点の joints は、この並びの番号）
	std::vector<Matrix4x4> inverseBindMatrices;  //!< 骨ごとの、バインドポーズの逆行列（joints と同じ数）
	int32_t skeleton = -1;                       //!< 骨の根元のノード（書かれていなければ -1）
};

/// <summary>
/// 描画の単位（glTF のメッシュの中の、1つの primitive）。1つのマテリアルで描く
/// </summary>
struct GltfPrimitive {
	std::string name;     //!< メッシュの名前
	int32_t node = -1;    //!< このメッシュを置いているノード
	int32_t material = -1; //!< マテリアルの番号（なければ -1 = 白）
	MeshData mesh;        //!< このエンジンの座標に直した頂点（スキンなしはノードの変換を反映済み。スキンありはバインドポーズのまま。SkinPrimitive で姿勢に合わせる）
	int32_t skin = -1;    //!< スキンの番号（スキンなしは -1）
	std::vector<std::array<uint16_t, 4>> joints; //!< 頂点ごとの骨の番号（スキンありのときだけ。mesh.vertices と同じ数）
	std::vector<Vector4> weights;                //!< 頂点ごとの骨の重み（同上。合計 1 になるように直したもの）
};

/// <summary>
/// glTF（.gltf / .glb / .vrm）を読んだ結果
/// </summary>
struct GltfModelData {
	std::vector<GltfPrimitive> primitives;
	std::vector<GltfMaterial> materials;
	std::vector<GltfImage> images;
	std::vector<GltfNode> nodes;
	std::vector<GltfSkin> skins;
	int32_t vrmVersion = 0;            //!< 0: VRM ではない、1: VRM 0.x、2: VRM 1.0
	std::vector<std::string> warnings; //!< 読めたが、使えなかったもの（対応していない機能など）

	/// <summary>
	/// 三角形の数の合計
	/// </summary>
	[[nodiscard]] size_t GetTriangleCount() const;
};

/// <summary>
/// glTF のファイル（.gltf / .glb / .vrm）を読み込む。
/// 座標は、glTF（右手系・+Z が正面）から、このエンジン（左手系）に直す（Z を反転し、正面が -Z = 初期のカメラの方を向く）。
/// VRM 0.x は、正面が -Z で作られているので、X を反転して、同じく初期のカメラの方を向くようにする
/// </summary>
/// <param name="filePath">ファイルのパス（UTF-8）</param>
/// <param name="out">読んだ結果</param>
/// <param name="error">失敗した理由</param>
/// <returns>読めたら true</returns>
[[nodiscard]] bool LoadGltfFile(const std::string& filePath, GltfModelData& out, std::string& error);

/// <summary>
/// メモリ上の glTF（JSON のテキスト、または GLB のバイト列）を読む
/// </summary>
/// <param name="data">ファイルの中身</param>
/// <param name="size">バイト数</param>
/// <param name="directoryPath">別ファイル（.bin・画像）を探すフォルダ（UTF-8。空ならカレントフォルダ）</param>
/// <param name="out">読んだ結果</param>
/// <param name="error">失敗した理由</param>
/// <returns>読めたら true</returns>
[[nodiscard]] bool ParseGltf(const uint8_t* data, size_t size, const std::string& directoryPath, GltfModelData& out, std::string& error);

/// <summary>
/// スキンありの primitive の頂点を、骨の姿勢に合わせて動かす（CPU で計算する）。
/// nodeWorlds は、ノードごとのワールド行列（data.nodes と同じ数。読み込んだときの姿勢なら、各ノードの worldMatrix）。
/// スキンなしの primitive は、そのまま写す
/// </summary>
/// <param name="data">読んだ glTF</param>
/// <param name="primitive">動かす primitive</param>
/// <param name="nodeWorlds">ノードごとのワールド行列</param>
/// <param name="out">動かした頂点（primitive.mesh.vertices と同じ数）</param>
void SkinPrimitive(const GltfModelData& data, const GltfPrimitive& primitive, const std::vector<Matrix4x4>& nodeWorlds, std::vector<VertexData>& out);

/// <summary>
/// 読み込んだときの姿勢での、ノードごとのワールド行列（SkinPrimitive に渡す用）
/// </summary>
[[nodiscard]] std::vector<Matrix4x4> GetRestPoseWorlds(const GltfModelData& data);

/// <summary>
/// glTF として読む拡張子か（".gltf" / ".glb" / ".vrm"。小文字にしたもの）
/// </summary>
[[nodiscard]] bool IsGltfExtension(const std::string& lowerExtension);

/// <summary>
/// Base64 の文字列をバイト列に戻す（data URI の中身用）。不正な文字があれば false
/// </summary>
[[nodiscard]] bool DecodeBase64(const std::string& text, std::vector<uint8_t>& out);

} // namespace Engine
