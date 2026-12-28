#pragma once
#include <memory>
#include "Math/Vector2.h"
#include "Math/Vector4.h"
#include "Math/Matrix4x4.h"
#include "Graphics/Material.h"
#include "Graphics/TextureManager.h"
#include "Editor/InspectorFields.h"

namespace Engine {

class SpriteCommon;

/// <summary>
/// 2D描画用のスプライト1枚を表すクラス。
/// 位置・大きさ・色・テクスチャなど、1枚ごとに違うデータだけを持ち、
/// 共有の四角形メッシュや描画の準備はSpriteCommonに任せる。
/// エディタで扱える（Inspectable。位置・回転・大きさ・色などを編集・上書きできる）
/// </summary>
class Sprite : public Inspectable {
public:
	Sprite();
	~Sprite() override;

	/// <summary>
	/// 白テクスチャで、指定サイズのスプライトを生成する（色だけで描く板など）
	/// </summary>
	/// <param name="common">共有データ・処理を持つSpriteCommon</param>
	/// <param name="width">スプライトの幅（ピクセル）</param>
	/// <param name="height">スプライトの高さ（ピクセル）</param>
	/// <returns>生成したスプライト</returns>
	[[nodiscard]] static std::unique_ptr<Sprite> Create(SpriteCommon* common, float width, float height);

	/// <summary>
	/// テクスチャを貼ったスプライトを、テクスチャと同じ大きさで生成する
	/// </summary>
	/// <param name="common">共有データ・処理を持つSpriteCommon</param>
	/// <param name="texture">貼るテクスチャ</param>
	/// <returns>生成したスプライト</returns>
	[[nodiscard]] static std::unique_ptr<Sprite> Create(SpriteCommon* common, const TextureHandle& texture);

	/// <summary>
	/// 初期化する。大きさと切り出し範囲は、テクスチャ全体に合わせる
	/// </summary>
	/// <param name="common">共有データ・処理を持つSpriteCommon</param>
	/// <param name="texture">貼るテクスチャ（白い板にしたい場合はSpriteCommon::GetDefaultTexture()）</param>
	void Initialize(SpriteCommon* common, const TextureHandle& texture);

	/// <summary>
	/// スプライトを描画する。先にSpriteCommon::PreDraw()を呼んでおくこと。
	/// 行列はここで現在の値から計算するので、事前の更新処理は要らない
	/// </summary>
	void Draw();

	/// <summary>
	/// 大きさと切り出し範囲を、テクスチャ全体の大きさ（ピクセル）に合わせる
	/// </summary>
	void AdjustTextureSize();

public: // エディタ（Inspectable。編集する項目は OnInspect に並べる）
	[[nodiscard]] const char* GetInspectorTypeName() const override { return "Sprite"; }

protected:
	void OnInspect(InspectorFields& fields) override;

public: // 配置
	/// <summary>
	/// 座標（ピクセル。画面左上が(0,0)）。アンカーポイントの位置がここに来る
	/// </summary>
	[[nodiscard]] const Vector2& GetPosition() const { return position_; }
	void SetPosition(const Vector2& position) { position_ = position; }

	/// <summary>
	/// 回転（ラジアン）。アンカーポイントを中心に回る（画面はY下向きなので、正の値で時計回り）
	/// </summary>
	[[nodiscard]] float GetRotation() const { return rotation_; }
	void SetRotation(float rotation) { rotation_ = rotation; }

	/// <summary>
	/// 表示する大きさ（ピクセル）。四角形のメッシュは共有なので、描画時に拡大して反映される
	/// </summary>
	[[nodiscard]] const Vector2& GetSize() const { return size_; }
	void SetSize(const Vector2& size) { size_ = size; }

	/// <summary>
	/// アンカーポイント（基準点）。{0,0}で左上、{0.5,0.5}で中心、{1,1}で右下
	/// </summary>
	[[nodiscard]] const Vector2& GetAnchorPoint() const { return anchorPoint_; }
	void SetAnchorPoint(const Vector2& anchorPoint) { anchorPoint_ = anchorPoint; }

public: // 見た目
	/// <summary>
	/// 色（テクスチャの色に掛け合わされる。aで半透明）
	/// </summary>
	[[nodiscard]] const Vector4& GetColor() const { return color_; }
	void SetColor(const Vector4& color) { color_ = color; }

	/// <summary>
	/// 左右反転・上下反転（UVで反転するので、裏面カリングで消えることはない）
	/// </summary>
	[[nodiscard]] bool IsFlipX() const { return isFlipX_; }
	[[nodiscard]] bool IsFlipY() const { return isFlipY_; }
	void SetFlipX(bool isFlipX) { isFlipX_ = isFlipX; }
	void SetFlipY(bool isFlipY) { isFlipY_ = isFlipY; }

	/// <summary>
	/// 表示するかどうか。falseのときDraw()は何もしない
	/// </summary>
	[[nodiscard]] bool IsVisible() const { return isVisible_; }
	void SetVisible(bool isVisible) { isVisible_ = isVisible; }

public: // テクスチャ
	/// <summary>
	/// テクスチャを差し替える。切り出し範囲はテクスチャ全体に戻す（大きさは変えない）
	/// </summary>
	void SetTexture(const TextureHandle& texture);
	[[nodiscard]] const TextureHandle& GetTexture() const { return texture_; }

	/// <summary>
	/// テクスチャの切り出し範囲の左上（テクスチャ上のピクセル座標）
	/// </summary>
	[[nodiscard]] const Vector2& GetTextureLeftTop() const { return textureLeftTop_; }
	void SetTextureLeftTop(const Vector2& leftTop) { textureLeftTop_ = leftTop; }

	/// <summary>
	/// テクスチャの切り出し範囲の大きさ（テクスチャ上のピクセル）
	/// </summary>
	[[nodiscard]] const Vector2& GetTextureSize() const { return textureSize_; }
	void SetTextureSize(const Vector2& textureSize) { textureSize_ = textureSize; }

	/// <summary>
	/// テクスチャの切り出し範囲をまとめて設定する（スプライトシートの1コマを表示するときなど）
	/// </summary>
	void SetTextureRect(const Vector2& leftTop, const Vector2& size) { textureLeftTop_ = leftTop; textureSize_ = size; }

	/// <summary>
	/// 追加のUV変換行列（UVスクロールなど）。0～1のUVに対して、反転・切り出しより先に掛かる。既定は単位行列
	/// </summary>
	[[nodiscard]] const Matrix4x4& GetUVTransform() const { return uvTransform_; }
	void SetUVTransform(const Matrix4x4& uvTransform) { uvTransform_ = uvTransform; }

private:
	/// <summary>
	/// テクスチャの実サイズ（ピクセル）を取得する。テクスチャが無い場合は{1,1}
	/// </summary>
	[[nodiscard]] Vector2 GetTextureResourceSize() const;

	/// <summary>
	/// 位置・回転・大きさ・アンカーポイントから、ワールド行列を作る
	/// </summary>
	[[nodiscard]] Matrix4x4 MakeWorldMatrix() const;

	/// <summary>
	/// 追加のUV変換・反転・切り出し範囲から、シェーダーに渡すUV変換行列を作る
	/// </summary>
	[[nodiscard]] Matrix4x4 MakeUVMatrix() const;

private:
	SpriteCommon* common_ = nullptr; // 共有データ・処理（所有はしない）

	// 配置
	Vector2 position_    = { 0.0f, 0.0f };
	float   rotation_    = 0.0f;
	Vector2 size_        = { 100.0f, 100.0f };
	Vector2 anchorPoint_ = { 0.0f, 0.0f };

	// 見た目
	Vector4 color_     = { 1.0f, 1.0f, 1.0f, 1.0f };
	bool    isFlipX_   = false;
	bool    isFlipY_   = false;
	bool    isVisible_ = true;

	// テクスチャ
	TextureHandle texture_;                       // 貼るテクスチャ（本体は TextureManager が持つ）
	Vector2   textureLeftTop_ = { 0.0f, 0.0f };
	Vector2   textureSize_    = { 1.0f, 1.0f };
	Matrix4x4 uvTransform_{};

	Material material_; // 描画時に色・UV行列・テクスチャを詰めて、定数バッファへ送る
};

} // namespace Engine
