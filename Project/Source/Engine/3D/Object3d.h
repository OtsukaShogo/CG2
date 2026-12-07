#pragma once
#include <d3d12.h>
#include <memory>
#include "../Math/TransformMatrix.h"
#include "../Math/WorldTransform.h"
#include "../Graphics/Material.h"

namespace Engine {

class Model;
class Object3dCommon;

/// <summary>
/// 3Dオブジェクト1体を表すクラス。
/// 位置・回転・拡大（ワールドトランスフォーム）とマテリアル（色・UV変換など）の、1体ごとに違うデータだけを持ち、
/// 形とテクスチャは共有のModelを、描画の準備（パイプライン・ライト・カメラ）はObject3dCommonを参照する
/// </summary>
class Object3d {
public:
	Object3d();
	~Object3d();

	/// <summary>
	/// モデルを参照する3Dオブジェクトを生成する
	/// </summary>
	/// <param name="model">参照する共有の描画データ（shared_ptrで保持するため、ModelManagerが先に手放しても問題ない）</param>
	/// <param name="common">全3Dオブジェクトで共有するデータ・処理</param>
	/// <returns>生成した3Dオブジェクト</returns>
	[[nodiscard]] static std::unique_ptr<Object3d> Create(
		std::shared_ptr<const Model> model,
		Object3dCommon* common);

	/// <summary>
	/// 描画する。先に Object3dCommon::PreDraw() を呼んでおくこと。
	/// ビュープロジェクション行列は Object3dCommon（今のカメラ）から取る
	/// </summary>
	void Draw();

public:

	/// <summary>
	/// マテリアルの色を取得する（変更可能）
	/// </summary>
	/// <returns>マテリアルの色</returns>
	Vector4& GetColor() { return material_.GetColor(); }

	/// <summary>
	/// 座標を取得する（変更可能）
	/// </summary>
	/// <returns>座標</returns>
	Vector3& GetTranslate() { return worldTransform_.translate; }

	/// <summary>
	/// 拡大縮小率を取得する（変更可能）
	/// </summary>
	/// <returns>拡大縮小率</returns>
	Vector3& GetScale() { return worldTransform_.scale; }

	/// <summary>
	/// 回転角を取得する（変更可能）
	/// </summary>
	/// <returns>回転角</returns>
	Vector3& GetRotate() { return worldTransform_.rotate; }

	/// <summary>
	/// マテリアルの色を設定する
	/// </summary>
	/// <param name="color">設定する色</param>
	void SetColor(const Vector4& color) { material_.SetColor(color); }

	/// <summary>
	/// テクスチャのGPUディスクリプタハンドルを設定する
	/// </summary>
	/// <param name="handle">設定するGPUディスクリプタハンドル</param>
	void SetTextureHandle(D3D12_GPU_DESCRIPTOR_HANDLE handle) { material_.SetTextureHandle(handle); }

	/// <summary>
	/// マテリアルを取得する（変更可能）。UV変換（テクスチャの繰り返しなど）や、ライティングの有無の設定に使う
	/// </summary>
	/// <returns>マテリアル</returns>
	Material& GetMaterial() { return material_; }

private:
	Object3dCommon* common_ = nullptr;   // 共有データ・処理（所有はしない）
	std::shared_ptr<const Model> model_; // 参照カウント方式。ModelManagerが手放してもObject3dが生きている限りデータは解放されない
	Material material_;
	WorldTransform worldTransform_ = { {1.0f,1.0f,1.0f},{0.0f,0.0f,0.0f},{0.0f,0.0f,0.0f} };
};

} // namespace Engine
