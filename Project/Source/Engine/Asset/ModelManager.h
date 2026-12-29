#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

#include "Animation/AnimationSet.h"
#include "Graphics/PrimitiveMesh.h"
#include "3D/Model.h"
#include "3D/Object3d.h"

namespace Engine {

class AssetFactory;

/// <summary>
/// モデル（Model: メッシュとテクスチャ）を、ファイルパスや図形の種類ごとに1つだけ作って共有するクラス。
/// TextureManager と同じく、同じパスを2回読み込まず、パスの表記ゆれ（区切り文字・大文字小文字）もそろえる。
/// 箱・球などの基本図形も、種類ごとに1つだけ作って使い回す。
/// 読み込んだモデルは Finalize まで保持する（シーンをまたいでも読み直さない）
/// </summary>
class ModelManager {
public:
	ModelManager() = default;
	~ModelManager() = default;

	// コピー禁止
	ModelManager(const ModelManager&) = delete;
	ModelManager& operator=(const ModelManager&) = delete;

	/// <summary>
	/// モデルの生成に使うAssetFactoryを受け取って保持する（Frameworkが初期化時に1度だけ呼ぶ）
	/// </summary>
	void Initialize(AssetFactory* factory);

	/// <summary>
	/// 保持しているモデルをすべて手放す（終了時、TextureManagerの終了処理より前に呼ぶ）。
	/// shared_ptrで共有しているので、まだ使っているObject3dがあれば、実際の解放はそれが破棄されるまで遅れる
	/// </summary>
	void Finalize();

	/// <summary>
	/// モデルのファイル（.obj / .gltf / .glb / .vrm）を読み込んで登録し、そのモデルを返す。読み込み済みなら、読み込まずにそれを返す。
	/// 読み込みに失敗した場合はログを出し、球のモデルで代用する（nullptrは返さない）。
	/// mtlで指定されたテクスチャもGPUへ転送するので、シーンの Initialize（またはゲームの OnInitialize）の中で呼ぶこと
	/// </summary>
	/// <param name="filePath">モデルのファイルのパス（例: "Resource/Model/plane.obj"、"Resource/Model/Chara.vrm"。UTF-8）</param>
	/// <returns>読み込んだモデル</returns>
	std::shared_ptr<Model> LoadModel(const std::string& filePath);

	/// <summary>
	/// 読み込み済みのモデルを探して返す。見つからない場合はログを出し、球のモデルで代用する（nullptrは返さない）
	/// </summary>
	/// <param name="filePath">LoadModel に渡したパス（表記ゆれ・大文字小文字の違いは同じものとみなす）</param>
	/// <returns>見つかったモデル</returns>
	[[nodiscard]] std::shared_ptr<Model> FindModel(const std::string& filePath);

	/// <summary>
	/// 基本図形のモデルを返す。種類ごとに、最初に呼ばれたときに1度だけ作る（テクスチャは白）。
	/// 頂点データだけなので、いつ呼んでもよい
	/// </summary>
	/// <param name="type">図形の種類</param>
	/// <returns>図形のモデル</returns>
	[[nodiscard]] std::shared_ptr<Model> GetPrimitive(PrimitiveType type);

	/// <summary>
	/// 読み込み済みのモデルを参照する、新しい3Dオブジェクトを生成する（見つからない場合は球で代用）
	/// </summary>
	/// <param name="filePath">LoadModel に渡したパス</param>
	[[nodiscard]] std::unique_ptr<Object3d> CreateObject3d(const std::string& filePath);

	/// <summary>
	/// 基本図形のモデルを参照する、新しい3Dオブジェクトを生成する
	/// </summary>
	/// <param name="type">図形の種類</param>
	[[nodiscard]] std::unique_ptr<Object3d> CreateObject3d(PrimitiveType type);

	/// <summary>
	/// 読み込み済みのファイルのモデルの数を取得する（基本図形は含まない。確認用）
	/// </summary>
	[[nodiscard]] size_t GetLoadedModelCount() const { return models_.size(); }

	/// <summary>
	/// アニメーションのファイル（.vrma / アニメーションの入った .glb など）を読み込む。読み込み済みなら、それを返す。
	/// モデルに当てるときは Model::GetClipsFor(*set) で、モデルの骨に合わせたものを取り出す
	/// </summary>
	/// <param name="filePath">ファイルのパス（例: "Resource/Animation/Walk.vrma"。UTF-8）</param>
	/// <returns>読み込んだもの（読めなかった場合は nullptr。理由はログに出す）</returns>
	std::shared_ptr<const AnimationSet> LoadAnimationSet(const std::string& filePath);

private:
	// PrimitiveType の数（PrimitiveType の最後の要素 + 1。種類を増やしたらここも合わせる）
	static constexpr size_t kPrimitiveTypeCount = static_cast<size_t>(PrimitiveType::kCone) + 1;

	AssetFactory* factory_ = nullptr;
	std::unordered_map<std::wstring, std::shared_ptr<Model>> models_;         // キーは MakeAssetKey で作る
	std::array<std::shared_ptr<Model>, kPrimitiveTypeCount> primitives_;     // 図形の種類ごとに1つ（未作成は nullptr）
	std::unordered_map<std::wstring, std::shared_ptr<const AnimationSet>> animationSets_; // キーは MakeAssetKey で作る（読めなかったものは nullptr）
};

} // namespace Engine
