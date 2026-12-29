#pragma once
#include <d3d12.h>
#include <memory>
#include <vector>
#include "Math/Matrix4x4.h"
#include "Graphics/Light.h"
#include "Core/FrameContext.h"
#include "Core/PipelineStateManager.h"

namespace Engine {

class CameraManager;
class Camera;
struct CameraHandle;
class ConstantBufferAllocator;
class Mesh;
class Model;

/// <summary>
/// 輪郭線・足元の影の頂点シェーダー（Object3dExtra.hlsli の ExtraParams）に送る値
/// </summary>
struct Object3dExtraParams {
	Matrix4x4 wvp;
	Matrix4x4 world;
	Matrix4x4 viewProjection;
	float vec[4] = {};    // 影: xyz = 光の向き、w = 床の高さ / 輪郭線: x = 画面の高さ（ピクセル）、y = 射影行列の [1][1]、z = いちばん細いときの太さ（ピクセル）
	float params[4] = {}; // x = 輪郭線の太さ、y = 1 輪郭線（メートル）・2 輪郭線（画面の割合）・3 影、z = 画面の高さ÷幅 / 影を床から浮かせる高さ
};

/// <summary>
/// 後でまとめて描く、足元の影（Object3d::Draw で積み、床などを描き終えた後に描く）
/// </summary>
struct Object3dShadowRequest {
	struct Part {
		const Mesh* mesh = nullptr;
		D3D12_GPU_VIRTUAL_ADDRESS palette = 0;  //!< 骨の行列（0 なら、骨で動かさない）
		D3D12_VERTEX_BUFFER_VIEW vertices{};    //!< 表情で作り直した頂点（BufferLocation が 0 なら、メッシュのもの）
	};
	std::shared_ptr<const Model> model; //!< 描き終わるまで、メッシュを手放さないように
	Matrix4x4 world;
	Matrix4x4 viewProjection;
	float planeY = 0.0f;   //!< 影を落とす床の高さ
	float opacity = 0.4f;  //!< 影の濃さ（0〜1）
	std::vector<Part> parts;
};

/// <summary>
/// 全3Dオブジェクト（Object3d）で共有するデータと処理をまとめたクラス。
/// 描画前の準備（PSO・ルートシグネチャ・ライト・カメラのセット）を1か所で行い、
/// ビュープロジェクション行列と平行光源（ライト）を全オブジェクトに提供する。Frameworkが1つだけ持つ
/// </summary>
class Object3dCommon {
public:
	Object3dCommon() = default;
	~Object3dCommon() = default;

	// コピー禁止（Object3dがポインタで参照するため）
	Object3dCommon(const Object3dCommon&) = delete;
	Object3dCommon& operator=(const Object3dCommon&) = delete;

	/// <summary>
	/// 描画に使う共有オブジェクトを受け取って保持する
	/// </summary>
	/// <param name="frameContext">「今フレームで使うべきコマンドリスト」を保持する共有オブジェクト</param>
	/// <param name="psoMgr">3D用のPSOを作成済みのPipelineStateManager</param>
	/// <param name="cameraMgr">ビュープロジェクション行列とカメラ位置の取得元</param>
	void Initialize(
		std::shared_ptr<const FrameContext> frameContext,
		PipelineStateManager* psoMgr,
		CameraManager* cameraMgr);

	/// <summary>
	/// 保持している共有オブジェクトを手放す（終了時に呼ぶ）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 3Dオブジェクトを描く前に1度呼ぶ。PSO・ルートシグネチャ・ライト(b1)・カメラ(b2)をセットする。
	/// ブレンドモードを変えたいときは、もう一度呼んでから続きを描く
	/// </summary>
	/// <param name="blendMode">以降の3Dオブジェクトに使うブレンドモード（既定は不透明）</param>
	void PreDraw(BlendMode blendMode = BlendMode::kNone);

	/// <summary>
	/// モデルの部分ごとに、裏面も描くか・半透明で描くかを切り替える（Object3d の Draw の中で使う）。
	/// 半透明は、PreDraw のブレンドモードが「なし」のときだけ、通常のアルファブレンドにする（加算などはそのまま）
	/// </summary>
	/// <param name="doubleSided">裏面も描くか</param>
	/// <param name="alphaBlend">半透明として、後ろと混ぜるか</param>
	/// <param name="skinned">骨で動かすか（GPU スキニング）</param>
	void SetPartPipeline(bool doubleSided, bool alphaBlend, bool skinned = false);

	/// <summary>
	/// SetPartPipeline で変えたパイプラインを、PreDraw のものに戻す
	/// </summary>
	void RestorePartPipeline() { SetPartPipeline(false, false, false); }

	/// <summary>
	/// 輪郭線のパイプラインにする（次の SetPartPipeline で、必ず積み直す）
	/// </summary>
	void SetOutlinePipeline(bool skinned);

public: // 足元の影
	/// <summary>
	/// 足元の影を、後で描くように積む（Object3d が使う）
	/// </summary>
	void AddShadow(Object3dShadowRequest&& request) { shadows_.push_back(std::move(request)); }

	/// <summary>
	/// 積んだ足元の影を描く。床などの 3D を描き終えた後に呼ぶ（スプライトの PreDraw と、シーンを描き終えたときに、自動で呼ばれる）。
	/// 描いた後は、3D を描く前に、もう一度 PreDraw を呼ぶこと
	/// </summary>
	void FlushShadows();

	/// <summary>
	/// 積んだ影を、描かずに捨てる（フレームの始めに Framework が呼ぶ。描かなかったものを持ち越さない）
	/// </summary>
	void DiscardShadows() { shadows_.clear(); }

public: // ライト
	/// <summary>
	/// 全3Dオブジェクトで共有する平行光源を取得する（変更可能）。シーンの Initialize で色・向き・強さを設定する
	/// </summary>
	[[nodiscard]] Light& GetLight() { return light_; }
	[[nodiscard]] const Light& GetLight() const { return light_; }

	/// <summary>
	/// ライトを初期値（白・真上から・強さ1）に戻す。シーン切り替えの直前にFrameworkが呼ぶので、
	/// 前のシーンで変えた設定は次のシーンに引き継がれない
	/// </summary>
	void ResetLight() { light_ = Light{}; }

	/// <summary>
	/// ライトを定数バッファへ書き込み、そのアドレスを返す（パーティクルなど、別のパイプラインで同じライトを使うとき用）
	/// </summary>
	[[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS GetLightAddress() const;

public: // 描画用
	/// <summary>
	/// デフォルトカメラを取得する。CameraManager の今のカメラ（デバッグカメラ使用中はデバッグカメラ）。
	/// 3Dオブジェクトは、生成時はこのカメラで写す
	/// </summary>
	[[nodiscard]] const Camera* GetDefaultCamera() const;

	/// <summary>
	/// 実際に描画に使うカメラを決める
	/// </summary>
	/// <param name="followActiveCamera">今のカメラに従うか（true ならデフォルトカメラ）</param>
	/// <param name="camera">固定したカメラ（無効なハンドルならカメラなし。削除済みならデフォルトカメラ）</param>
	/// <returns>描画に使うカメラ（カメラなしなら nullptr）。デバッグカメラ使用中は、デバッグカメラ</returns>
	[[nodiscard]] const Camera* GetDrawCamera(bool followActiveCamera, const CameraHandle& camera) const;

	/// <summary>
	/// デフォルトカメラ（デバッグカメラ使用中はそちら）の位置の定数バッファ(b2)のアドレスを取得する（PreDraw でセットしたもの）
	/// </summary>
	[[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS GetDefaultCameraAddress() const { return defaultCameraAddress_; }

	/// <summary>
	/// 今フレームのコマンドリストを取得する
	/// </summary>
	[[nodiscard]] ID3D12GraphicsCommandList* GetCommandList() const { return frameContext_->commandList; }

	/// <summary>
	/// 今フレームの定数バッファの切り出し元を取得する
	/// </summary>
	[[nodiscard]] ConstantBufferAllocator& GetConstantBuffers() const { return *frameContext_->constantBuffers; }

	/// <summary>
	/// 今シーンを描いている範囲の高さ（ピクセル）
	/// </summary>
	[[nodiscard]] float GetSceneHeight() const { return frameContext_->sceneHeight; }

private:
	std::shared_ptr<const FrameContext> frameContext_; // Draw時に「今フレームのcommandList」を都度参照する
	PipelineStateManager* psoMgr_ = nullptr;
	CameraManager* cameraMgr_ = nullptr;
	Light light_; // 全3Dオブジェクトで共有する平行光源
	D3D12_GPU_VIRTUAL_ADDRESS defaultCameraAddress_ = 0; // PreDraw でセットした、デフォルトカメラの位置の定数バッファ
	BlendMode blendMode_ = BlendMode::kNone; // PreDraw で指定したブレンドモード
	BlendMode boundBlendMode_ = BlendMode::kNone; // 今セットしているパイプラインのブレンドモード
	bool boundDoubleSided_ = false;          // 今セットしているパイプラインが、裏面も描くものか
	bool boundSkinned_ = false;              // 今セットしているパイプラインが、骨で動かすものか
	bool boundValid_ = true;                 // 今セットしているパイプラインが、bound〜 のものか（輪郭線などに変えたら false）
	std::vector<Object3dShadowRequest> shadows_; // 後で描く足元の影
};

} // namespace Engine
