#pragma once
#include <d3d12.h>
#include <memory>
#include <string>
#include <vector>
#include "Math/TransformMatrix.h"
#include "Math/WorldTransform.h"
#include "Graphics/Material.h"
#include "Graphics/VertexData.h"
#include "CameraHandle.h"
#include "Editor/InspectorFields.h"

namespace Engine {

class Animator;
class SpringBoneSystem;
class Model;
class Object3dCommon;
struct ModelPart;
struct Object3dShadowRequest;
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

	/// <summary>
	/// 骨のアニメーション（骨のあるモデル（glTF）のときだけある。ないときは nullptr）。
	/// 例: object->GetAnimator()->Play(object->GetModel()->FindAnimation("Walk"));
	/// </summary>
	[[nodiscard]] Animator* GetAnimator() { return animator_.get(); }
	[[nodiscard]] const Animator* GetAnimator() const { return animator_.get(); }

	/// <summary>
	/// 骨のアニメーションを進める（毎フレーム、Draw の前に 1回呼ぶ。骨のないモデルでは、何もしない）。
	/// </summary>
	/// <param name="deltaTime">進める時間（秒）</param>
	void UpdateAnimation(float deltaTime);

	/// <summary>
	/// 揺れもの（髪・スカート・胸など。VRM のスプリングボーン）を動かす（揺れもののないモデルでは、何もしない）。
	/// UpdateAnimation の中で呼ぶので、ふつうは呼ばなくてよい。Animator を直接進めたとき（AnimationController など）は、その後に呼ぶ
	/// </summary>
	/// <param name="deltaTime">進める時間（秒）</param>
	void UpdateSpringBones(float deltaTime);

	/// <summary>
	/// 揺れもの（揺れもののあるモデルのときだけある。ないときは nullptr）。GetSettings で揺れの強さを変えられる
	/// </summary>
	[[nodiscard]] SpringBoneSystem* GetSpringBones() { return springBones_.get(); }
	[[nodiscard]] const SpringBoneSystem* GetSpringBones() const { return springBones_.get(); }

	/// <summary>
	/// 表情の強さ（0〜1）を決める（VRM の名前: happy・angry・sad・relaxed・surprised・aa・ih・ou・ee・oh・blink など。
	/// モデルにない表情は、何もしない）。例: object->SetExpression("happy", 1.0f);
	/// </summary>
	void SetExpression(const std::string& name, float weight);
	[[nodiscard]] float GetExpression(const std::string& name) const;
	/// <summary>
	/// すべての表情を 0 にする
	/// </summary>
	void ResetExpressions();
	/// <summary>
	/// 表情があるモデルか
	/// </summary>
	[[nodiscard]] bool HasExpressions() const;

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
	/// 輪郭線の描き方
	/// </summary>
	enum class OutlineMode {
		kFile, //!< モデルのファイル（VRM の MToon）の設定のまま（輪郭線のない部分には描かない）
		kAll,  //!< 目・顔のパーツ・半透明の部分以外に、決めた太さで描く（VRoid のモデルなど、ファイルでは輪郭線なしのとき）
		kNone, //!< 描かない
	};
	/// <summary>
	/// 輪郭線の設定。width は kAll のときの太さ（メートル）、widthScale はファイルの太さに掛ける倍率（kFile のとき）、
	/// color は、モデルの輪郭線の色に掛ける色（白で、モデルのまま）
	/// </summary>
	void SetOutline(OutlineMode mode, float width = 0.002f, float widthScale = 1.0f, const Vector4& color = { 1.0f, 1.0f, 1.0f, 1.0f }) {
		outlineMode_ = mode;
		outlineWidth_ = width;
		outlineWidthScale_ = widthScale;
		outlineColor_ = color;
	}
	[[nodiscard]] OutlineMode GetOutlineMode() const { return outlineMode_; }

	/// <summary>
	/// 足元の影（光の向きに、床へ押しつぶした形を、半透明の黒で描く）。
	/// 床の高さは、モデルのいちばん下（読み込んだときの姿勢）+ heightOffset。床などを描き終えた後にまとめて描く
	/// </summary>
	void SetShadow(bool enabled, float opacity = 0.4f, float heightOffset = 0.0f) {
		shadowEnabled_ = enabled;
		shadowOpacity_ = opacity;
		shadowHeightOffset_ = heightOffset;
	}
	[[nodiscard]] bool IsShadowEnabled() const { return shadowEnabled_; }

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
	// モデルに骨があれば Animator を作って骨格を渡し、なければ Animator をなくす
	void BindAnimator();

	// 部分に分かれたモデル（glTF）を、部分ごとのマテリアルで描く（輪郭線も。影は、描く部分を shadow に入れる）
	void DrawParts(ID3D12GraphicsCommandList* commandList, ConstantBufferAllocator& constantBuffers, Object3dShadowRequest* shadow);

	// この部分に、輪郭線を描くか・太さ（0 なら描かない）・太さの決め方（1 メートル、2 画面の割合）
	[[nodiscard]] float OutlineWidthOf(const ModelPart& part, float& mode) const;

private:
	Object3dCommon* common_ = nullptr;   // 共有データ・処理（所有はしない）
	CameraHandle camera_;                // 固定したカメラ（followActiveCamera_ が false のときだけ使う）
	bool followActiveCamera_ = true;     // true なら、CameraManager の今のカメラで写す
	std::shared_ptr<const Model> model_; // 参照カウント方式。ModelManagerが手放してもObject3dが生きている限りデータは解放されない
	std::unique_ptr<Animator> animator_; // 骨のアニメーション（骨のあるモデルのときだけ）
	std::unique_ptr<SpringBoneSystem> springBones_; // 揺れもの（揺れもののあるモデルのときだけ）
	std::vector<Matrix4x4> skinMatrices_; // 骨の行列を作るときの、作業用（毎回確保しないように持っておく）
	std::vector<float> expressionWeights_; // 表情ごとの強さ（モデルの GetExpressions と同じ並び）
	std::vector<std::vector<float>> morphWeights_; // 部分ごと・表情の形ごとの強さ（描くときの作業用）
	// 表情を付けた頂点（部分ごと。強さが変わらなければ、作り直さずに使う）。
	// GPU へ送るメモリ（書き込み専用で、読むととても遅い）の上では計算せず、ここで作ってから 1 回で写す
	struct MorphCache {
		const VertexData* source = nullptr; // 作ったときの、元の頂点（モデルが変わったら作り直す）
		std::vector<float> weights;         // 作ったときの強さ
		std::vector<VertexData> vertices;
	};
	std::vector<MorphCache> morphCache_;
	// 表情を付けた頂点を作って（強さが前と同じなら、作ったものを使う）、このフレームのバッファに写す（付ける表情がなければ、空の view）
	static D3D12_VERTEX_BUFFER_VIEW UploadMorphedVertices(const ModelPart& part, const std::vector<float>& weights, MorphCache& cache,
		ConstantBufferAllocator& constantBuffers);
	std::vector<D3D12_VERTEX_BUFFER_VIEW> morphViews_; // このフレームに送った、表情を付けた頂点（部分ごと。送っていなければ空）
	Material material_;
	float toonShadeShift_ = 0.0f;                        // トゥーンの影の出方（大きいほど明るい側が広い）
	Vector4 toonShadeColor_ = { 1.0f, 1.0f, 1.0f, 1.0f }; // トゥーンの影の色に掛ける色
	WorldTransform worldTransform_ = { {1.0f,1.0f,1.0f},{0.0f,0.0f,0.0f},{0.0f,0.0f,0.0f} };
	// 輪郭線
	OutlineMode outlineMode_ = OutlineMode::kFile;
	float outlineWidth_ = 0.002f;
	float outlineWidthScale_ = 1.0f;
	Vector4 outlineColor_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	// 足元の影
	bool shadowEnabled_ = false;
	float shadowOpacity_ = 0.4f;
	float shadowHeightOffset_ = 0.0f;
	// 描くときの作業用（Draw で決め、DrawParts で使う）
	Matrix4x4 drawWorld_;
	Matrix4x4 drawViewProjection_;
	float drawAspect_ = 1.0f; // 画面の高さ÷幅
	float drawProjectionScale_ = 1.0f; // カメラの射影行列の [1][1]（輪郭線の太さを、ピクセルに直すのに使う）
	static constexpr float kOutlineMinPixels = 1.5f; // 輪郭線のいちばん細いときの太さ（ピクセル。これより細い線は、この太さで薄く描く）
};

} // namespace Engine
