#pragma once
#include "Math/Vector3.h"
#include "Math/Vector2.h"
#include "Math/Ray.h"
#include "Math/Matrix4x4.h"
#include "Graphics/ConstantBufferAllocator.h"
#include "Editor/InspectorFields.h"

namespace Engine {

/// <summary>
/// 3D描画の投影方式
/// </summary>
enum class ProjectionType {
	kPerspective,  //!< 透視投影
	kOrthographic, //!< 平行投影
};

/// <summary>
/// 3D/2D描画用のビュー・プロジェクション行列を管理するカメラクラス。
/// エディタで扱える（Inspectable。位置・回転・投影の設定を編集・上書きできる）
/// </summary>
class Camera : public Inspectable {
public:

	/// <summary>
	/// シェーダーに渡すカメラ情報
	/// </summary>
	struct CameraForGPU {
		Vector3 worldPosition;
	};

	/// <summary>
	/// カメラ情報を今フレームの定数バッファへ書き込み、そのGPU仮想アドレスを返す
	/// </summary>
	/// <param name="constantBuffers"></param>
	/// <returns></returns>
	[[nodiscard]] D3D12_GPU_VIRTUAL_ADDRESS GetCameraAddress(ConstantBufferAllocator& constantBuffers) const {
		CameraForGPU data{ translate_ };
		return constantBuffers.Upload(data);
	}

	/// <summary>
	/// コンストラクタ
	/// </summary>
	Camera();

	/// <summary>
	/// デストラクタ
	/// </summary>
	~Camera();

	/// <summary>
	/// カメラの初期化を行う
	/// </summary>
	void Initialize();

	/// <summary>
	/// ビュー・プロジェクション行列を更新する
	/// </summary>
	void Update();

public: // setter（行列計算の材料となる値を設定する。行列への反映は次の Update()）
	/// <summary>
	/// 回転をオイラー角で設定する（回転行列はすぐに作り直す）
	/// </summary>
	/// <param name="rotate">X・Y・Z軸の回転角（ラジアン）</param>
	void SetRotate(const Vector3& rotate);

	/// <summary>
	/// 回転（オイラー角）に加算する（回転行列はすぐに作り直す）
	/// </summary>
	/// <param name="deltaX">X軸まわりの回転の増分（ラジアン。上下を向く）</param>
	/// <param name="deltaY">Y軸まわりの回転の増分（ラジアン。左右を向く）</param>
	void AddRotation(float deltaX, float deltaY);

	/// <summary>
	/// 位置を設定する
	/// </summary>
	void SetTranslate(const Vector3& translate) { translate_ = translate; }

	/// <summary>
	/// 垂直方向の視野角を設定する（ラジアン）
	/// </summary>
	void SetFovY(float fovY) { fovY_ = fovY; }

	/// <summary>
	/// アスペクト比（幅 / 高さ）を設定する。既定はウィンドウの縦横比
	/// </summary>
	void SetAspectRatio(float aspectRatio) { aspectRatio_ = aspectRatio; }

	/// <summary>
	/// ニアクリップ距離を設定する
	/// </summary>
	void SetNearClip(float nearClip) { nearClip_ = nearClip; }

	/// <summary>
	/// ファークリップ距離を設定する
	/// </summary>
	void SetFarClip(float farClip) { farClip_ = farClip; }

	/// <summary>
	/// 投影方式を設定する
	/// </summary>
	void SetProjectionType(ProjectionType type) { projectionType_ = type; }

	/// <summary>
	/// 平行投影時の表示範囲の高さ（ワールド単位）を設定する。幅はアスペクト比から決まる
	/// </summary>
	void SetOrthoHeight(float orthoHeight) { orthoHeight_ = orthoHeight; }

public: // getter
	/// <summary>
	/// カメラのワールド行列（回転 × 平行移動）を取得する
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetWorldMatrix() const { return worldMatrix_; }

	/// <summary>
	/// ビュー行列（カメラのワールド行列の逆行列）を取得する
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }

	/// <summary>
	/// プロジェクション行列を取得する
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetProjectionMatrix() const { return projMatrix_; }

	/// <summary>
	/// ビュープロジェクション行列（ビュー × プロジェクション）を取得する
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetViewProjectionMatrix() const { return viewProjection_; }

	/// <summary>
	/// 回転行列を取得する（オイラー角から作ったもの）
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetRotateMatrix() const { return rotateMatrix_; }

	/// <summary>
	/// 回転（オイラー角、ラジアン）を取得する
	/// </summary>
	[[nodiscard]] const Vector3& GetRotate() const { return rotate_; }

	/// <summary>
	/// 位置を取得する
	/// </summary>
	[[nodiscard]] const Vector3& GetTranslate() const { return translate_; }

	[[nodiscard]] float GetFovY() const { return fovY_; }
	[[nodiscard]] float GetAspectRatio() const { return aspectRatio_; }
	[[nodiscard]] float GetNearClip() const { return nearClip_; }
	[[nodiscard]] float GetFarClip() const { return farClip_; }
	[[nodiscard]] ProjectionType GetProjectionType() const { return projectionType_; }
	[[nodiscard]] float GetOrthoHeight() const { return orthoHeight_; }

public: // 座標変換
	/// <summary>
	/// 画面上の点を通る視線（ワールド空間）を取得する。投影方式を問わず使える
	/// </summary>
	/// <param name="screenPos">スクリーン座標（左上原点、ピクセル単位）</param>
	/// <returns>画面上の点を通る視線</returns>
	[[nodiscard]] Ray ScreenToRay(const Vector2& screenPos) const;

	/// <summary>
	/// 画面上の点を通る視線と、水平面（y = planeY）との交点を求める。見下ろし型ゲームのマウスエイム用
	/// </summary>
	/// <param name="screenPos">スクリーン座標（左上原点、ピクセル単位）</param>
	/// <param name="planeY">交差させる水平面の高さ</param>
	/// <param name="outPoint">交点（交差した場合のみ書き込まれる）</param>
	/// <returns>交差した場合はtrue（視線が水平面と平行、または面が視線の後ろにある場合はfalse）</returns>
	[[nodiscard]] bool ScreenToWorldOnPlane(const Vector2& screenPos, float planeY, Vector3* outPoint) const;

	/// <summary>
	/// ワールド座標をスクリーン座標へ変換する
	/// </summary>
	/// <param name="worldPos">ワールド座標</param>
	/// <returns>スクリーン座標（左上原点、ピクセル単位）</returns>
	[[nodiscard]] Vector2 WorldToScreen(const Vector3& worldPos) const;

public: // エディタ（Inspectable。編集する項目は OnInspect に並べる）
	[[nodiscard]] const char* GetInspectorTypeName() const override { return "Camera"; }
	[[nodiscard]] std::optional<InspectorBounds> GetInspectorBounds() const override;

protected:
	void OnInspect(InspectorFields& fields) override;
	void OnInspectorChanged() override;

private:
	// オイラー角（rotate_）から回転行列を作り直す
	void UpdateRotateMatrix();

private:
	// 初期値はすべてコンストラクタで設定する（メンバーは、ここに書いた順に初期化される。
	// 行列は、その材料となる値より後に並べておくこと）

	// --- ビュー行列のもと（カメラのワールド行列） ---
	Vector3 rotate_;          // 回転（オイラー角、ラジアン）
	Vector3 translate_;       // 位置
	Matrix4x4 rotateMatrix_;  // rotate_ から作った回転行列
	Matrix4x4 worldMatrix_;   // 回転 × 平行移動
	Matrix4x4 viewMatrix_;    // ワールド行列の逆行列

	// --- プロジェクション行列のもと ---
	float fovY_;              // 垂直方向の視野角（ラジアン）
	float aspectRatio_;       // アスペクト比（幅 / 高さ）
	float nearClip_;          // ニアクリップ距離
	float farClip_;           // ファークリップ距離
	Matrix4x4 projMatrix_;

	// --- 合成した行列 ---
	Matrix4x4 viewProjection_;
	Matrix4x4 inverseViewProjection_; // スクリーン→ワールド変換用

	ProjectionType projectionType_;
	float orthoHeight_;       // 平行投影時にカメラが映すワールド上の高さ
};

} // namespace Engine
