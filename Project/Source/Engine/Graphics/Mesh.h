#pragma once
#include <vector>
#include <memory>
#include <d3d12.h>
#include <wrl/client.h>
#include <string>
#include <sstream>
#include "VertexData.h"
#include "PrimitiveMesh.h"

namespace Engine {

class Material;

/// <summary>
/// 頂点・インデックスデータとマテリアルを保持し、GPUへのアップロードと描画を行うクラス
/// </summary>
class Mesh {
public:
	/// <summary>
	/// コンストラクタ
	/// </summary>
	Mesh();

	/// <summary>
	/// デストラクタ
	/// </summary>
	~Mesh();

	/// <summary>
	/// 球メッシュを生成する（半径1）
	/// </summary>
	/// <param name="subdivision">球の分割数</param>
	void CreateSphere(uint32_t subdivision = 16);

	/// <summary>
	/// 矩形メッシュを生成する（左上が原点、+Yが下。Sprite用）
	/// </summary>
	/// <param name="width">矩形の幅</param>
	/// <param name="height">矩形の高さ</param>
	void CreateRect(float width, float height);

	/// <summary>
	/// 直方体メッシュを生成する（原点中心）
	/// </summary>
	/// <param name="size">X・Y・Zそれぞれの長さ</param>
	void CreateBox(const Vector3& size = { 1.0f, 1.0f, 1.0f });

	/// <summary>
	/// 水平な板メッシュ（XZ平面、法線は+Y）を生成する
	/// </summary>
	void CreatePlane(float width = 1.0f, float depth = 1.0f);

	/// <summary>
	/// 円柱メッシュ（Y軸方向）を生成する
	/// </summary>
	void CreateCylinder(float radius = 0.5f, float height = 1.0f, uint32_t segments = 24);

	/// <summary>
	/// 円錐メッシュ（頂点が+Y側）を生成する
	/// </summary>
	void CreateCone(float radius = 0.5f, float height = 1.0f, uint32_t segments = 24);

	/// <summary>
	/// CPU側の頂点・インデックスデータをそのままメッシュにする（Upload()でGPUへ転送する）
	/// </summary>
	void SetMeshData(MeshData&& data);

	/// <summary>
	/// 骨で動かすための、頂点ごとの骨の番号と重みを設定する（頂点と同じ数。Upload の前に呼ぶ）。
	/// 設定したメッシュは、骨付き用のパイプライン（GPU スキニング）で描く
	/// </summary>
	void SetSkinData(std::vector<SkinVertexData>&& skin) { skin_ = std::move(skin); }

	/// <summary>
	/// 骨の番号と重みを持っているか
	/// </summary>
	[[nodiscard]] bool HasSkin() const { return !skin_.empty(); }

	/// <summary>
	/// objファイルを読み込み、頂点・マテリアルデータを生成する。
	/// 多角形の面は三角形に分割し、UV・法線が無い頂点は既定値（法線は面から計算）で補う。
	/// 読み込めなかった場合はログを出して false を返し、メッシュは空になる
	/// </summary>
	/// <param name="directoryPath">objファイルが存在するディレクトリパス</param>
	/// <param name="filename">読み込むobjファイル名</param>
	/// <returns>頂点を1つ以上読み込めた場合は true</returns>
	[[nodiscard]] bool LoadObjFile(const std::string& directoryPath, const std::string& filename);

	/// <summary>
	/// 頂点・インデックスデータをGPUへ転送する
	/// </summary>
	/// <param name="device">D3D12デバイス</param>
	void Upload(ID3D12Device* device);

	/// <summary>
	/// メッシュを描画する
	/// </summary>
	/// <param name="commandList">描画コマンドを積むコマンドリスト</param>
	/// <param name="instanceCount">インスタンシング描画するインスタンス数</param>
	void Draw(ID3D12GraphicsCommandList* commandList, uint32_t instanceCount = 1) const;

	/// <summary>
	/// 頂点だけ差し替えて描画する（表情などで、頂点を動かしたもの。並びと数は、このメッシュと同じ）
	/// </summary>
	/// <param name="vertices">差し替える頂点のバッファ（スロット 0）</param>
	void DrawWithVertices(ID3D12GraphicsCommandList* commandList, const D3D12_VERTEX_BUFFER_VIEW& vertices) const;

	/// <summary>
	/// 頂点（CPU に残している元の値）
	/// </summary>
	[[nodiscard]] const std::vector<VertexData>& GetVertices() const { return vertices_; }

	/// <summary>
	/// 頂点数を取得する
	/// </summary>
	/// <returns>頂点数</returns>
	uint32_t GetVertexCount() const { return static_cast<uint32_t>(vertices_.size()); }

	/// <summary>
	/// 三角形の数を取得する
	/// </summary>
	[[nodiscard]] uint32_t GetTriangleCount() const { return static_cast<uint32_t>((indices_.empty() ? vertices_.size() : indices_.size()) / 3); }

	/// <summary>
	/// すべての頂点を囲む、軸に平行な箱（ローカル空間）を求める（エディタの選択の枠などに使う）
	/// </summary>
	/// <param name="outMin">箱の最小の角</param>
	/// <param name="outMax">箱の最大の角</param>
	/// <returns>頂点がない場合は false（outMin / outMax は変えない）</returns>
	bool ComputeLocalBounds(Vector3& outMin, Vector3& outMax) const;

	/// <summary>
	/// マテリアルが参照するテクスチャファイルパスを取得する（マテリアル・テクスチャ指定がない場合は空文字）
	/// </summary>
	/// <returns>テクスチャファイルパス</returns>
	const std::string& GetTextureFilePath() const;

private:
	/// <summary>
	/// "v"行（頂点座標）を解析し、positionsへ追加する
	/// </summary>
	static void ParseVertexLine(std::istringstream& s, std::vector<Vector4>& positions);

	/// <summary>
	/// "vt"行（UV座標）を解析し、texcoordsへ追加する
	/// </summary>
	static void ParseTexcoordLine(std::istringstream& s, std::vector<Vector2>& texcoords);

	/// <summary>
	/// "vn"行（法線）を解析し、normalsへ追加する
	/// </summary>
	static void ParseNormalLine(std::istringstream& s, std::vector<Vector3>& normals);

	/// <summary>
	/// "f"行（面）を解析し、対応する頂点をvertices_へ追加する（失敗した面は追加せず false を返す）
	/// </summary>
	bool ParseFaceLine(
		std::istringstream& s,
		const std::vector<Vector4>& positions,
		const std::vector<Vector2>& texcoords,
		const std::vector<Vector3>& normals);

	/// <summary>
	/// "mtllib"行（マテリアルテンプレートライブラリ）を解析し、material_を読み込む
	/// </summary>
	void ParseMtllibLine(std::istringstream& s, const std::string& directoryPath);

private:
	std::vector<VertexData> vertices_;
	std::vector<SkinVertexData> skin_; // 骨の番号と重み（骨で動かすメッシュだけ）
	std::unique_ptr<Material> material_;

	std::vector<uint32_t>   indices_;

	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vbv_{};

	Microsoft::WRL::ComPtr<ID3D12Resource> skinResource_; // 骨の番号と重み（スロット 1）
	D3D12_VERTEX_BUFFER_VIEW skinView_{};

	Microsoft::WRL::ComPtr<ID3D12Resource> indexResource_;
	D3D12_INDEX_BUFFER_VIEW ibv_{};
};

} // namespace Engine
