#pragma once
#include <d3d12.h>
#include <memory>
#include "Math/TransformMatrix.h"
#include "Math/WorldTransform.h"
#include "Graphics/Material.h"
#include "CameraHandle.h"
#include "Editor/InspectorFields.h"

namespace Engine {

class Model;
class Object3dCommon;
class Camera;

/// <summary>
/// 3Dオブジェクト1体を表すクラス。
/// 位置・回転・拡大（ワールドトランスフォーム）とマテリアル（色・UV変換など）の、1体ごとに違うデータだけを持ち、
/// 形とテクスチャは共有のModelを、描画の準備（パイプライン・ライト・カメラ）はObject3dCommonを参照する。
/// エディタで扱える（Inspectable。位置・回転・拡大・色・ライティング・光沢度を編集・上書きできる）
/// </summary>
class Object3d : public Inspectable {
public:
	Object3d();
	~Object3d() override;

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

	/// <summary>
	/// 参照するモデルを差し替える（テクスチャも、そのモデルのものになる）。nullptr なら何もしない
	/// </summary>
	void SetModel(std::shared_ptr<const Model> model);

	/// <summary>
	/// 参照しているモデル
	/// </summary>
	[[nodiscard]] const std::shared_ptr<const Model>& GetModel() const { return model_; }

public: // エディタ（Inspectable。編集する項目は OnInspect に並べる）
	[[nodiscard]] const char* GetInspectorTypeName() const override { return "Object3d"; }
	[[nodiscard]] std::optional<InspectorBounds> GetInspectorBounds() const override;

protected:
	void OnInspect(InspectorFields& fields) override;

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

	/// <summary>
	/// トゥーンの陰影（VRM の MToon の部分）の、影の出方を変える。
	/// shift を大きくすると明るい側が広がり、小さく（負に）すると影が広がる（0 で、モデルのまま）。
	/// shadeColor は、モデルの影の色に掛ける色（白で、モデルのまま。明るくすると影が薄くなる）
	/// </summary>
	void SetToonShade(float shift, const Vector4& shadeColor) {
		toonShadeShift_ = shift;
		toonShadeColor_ = shadeColor;
	}
	[[nodiscard]] float GetToonShadeShift() const { return toonShadeShift_; }
	[[nodiscard]] const Vector4& GetToonShadeColor() const { return toonShadeColor_; }

	/// <summary>
	/// このオブジェクトを写すカメラを固定する（CameraManager で今のカメラを切り替えても、このカメラで写す）。
	/// 無効なハンドル（CameraHandle{}）を渡すと、カメラなし（ワールド行列のまま）になる。
	/// 固定したカメラが削除された場合は、今のカメラで写す。デバッグカメラ使用中（F1）は、デバッグカメラで写す
	/// </summary>
	/// <param name="camera">写すカメラのハンドル（CameraManager::CreateCamera で作ったもの）</param>
	void SetCamera(CameraHandle camera) {
		camera_ = camera;
		followActiveCamera_ = false;
	}

	/// <summary>
	/// CameraManager の今のカメラで写すようにする（生成時はこの状態。今のカメラを切り替えると、一緒に切り替わる）
	/// </summary>
	void UseActiveCamera() {
		camera_ = CameraHandle{};
		followActiveCamera_ = true;
	}

	/// <summary>
	/// 固定したカメラを取得する（今のカメラに従っている場合は、無効なハンドル）
	/// </summary>
	[[nodiscard]] CameraHandle GetCamera() const { return camera_; }

	/// <summary>
	/// CameraManager の今のカメラに従っているか
	/// </summary>
	[[nodiscard]] bool IsFollowingActiveCamera() const { return followActiveCamera_; }

private:
	// 部分に分かれたモデル（glTF）を、部分ごとのマテリアルで描く
	void DrawParts(ID3D12GraphicsCommandList* commandList, ConstantBufferAllocator& constantBuffers);

private:
	Object3dCommon* common_ = nullptr;   // 共有データ・処理（所有はしない）
	CameraHandle camera_;                // 固定したカメラ（followActiveCamera_ が false のときだけ使う）
	bool followActiveCamera_ = true;     // true なら、CameraManager の今のカメラで写す
	std::shared_ptr<const Model> model_; // 参照カウント方式。ModelManagerが手放してもObject3dが生きている限りデータは解放されない
	Material material_;
	float toonShadeShift_ = 0.0f;                        // トゥーンの影の出方（大きいほど明るい側が広い）
	Vector4 toonShadeColor_ = { 1.0f, 1.0f, 1.0f, 1.0f }; // トゥーンの影の色に掛ける色
	WorldTransform worldTransform_ = { {1.0f,1.0f,1.0f},{0.0f,0.0f,0.0f},{0.0f,0.0f,0.0f} };
};

} // namespace Engine
