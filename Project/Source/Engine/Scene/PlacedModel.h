#pragma once
#include <memory>
#include <optional>
#include <string>

#include "PlacedObject.h"
#include "3D/Object3d.h"

namespace Engine {

/// <summary>
/// エディタで置くモデル（コンテンツブラウザから .obj をビューポートへドラッグすると、これが置かれる）。
/// モデル・テクスチャ（素材のパス）・色・ライティングを持ち、パスを変えると、その場で読み込み直す
/// </summary>
class PlacedModel : public PlacedObject {
public:
	static constexpr const char* kTypeName = "Model"; //!< 保存する型の名前（型の名前がないファイルも、これとして読む）

	PlacedModel();
	~PlacedModel() override;

	void Draw() override;
	[[nodiscard]] bool ShowsMarker() const override { return false; } // モデルが見えるので、目印は出さない
	[[nodiscard]] std::optional<InspectorBounds> GetInspectorBounds() const override;

	[[nodiscard]] const std::string& GetModelPath() const { return modelPath_; }

	/// <summary>
	/// モデルを差し替える（"Resource/..." の .obj。空なら箱）
	/// </summary>
	void SetModelPath(const std::string& path);

	/// <summary>
	/// 描画に使う3Dオブジェクト（中身を直接いじるとき。値は Draw のたびに、この物の値で上書きされる）
	/// </summary>
	[[nodiscard]] Object3d* GetObject3d() { return object_.get(); }

protected:
	void OnCreated() override;
	void OnProperties(InspectorFields& fields) override;
	void OnPropertiesChanged() override;

private:
	// モデル・テクスチャのパスが、読み込んだものと違えば、読み込み直す
	void ApplyAssets();
	// この物の値を、描画に使う3Dオブジェクトへ写す
	void Sync() const;

	std::string modelPath_;   // 空なら箱
	std::string texturePath_; // 空ならモデルのテクスチャ
	Vector4 color_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	bool lighting_ = true;
	float shininess_ = 40.0f;
	float toonShadeShift_ = 0.0f;                        // トゥーン（VRM）の影の出方。大きいほど明るい側が広い
	Vector4 toonShadeColor_ = { 1.0f, 1.0f, 1.0f, 1.0f }; // トゥーン（VRM）の影の色に掛ける色

	std::string loadedModelPath_;
	std::string loadedTexturePath_;
	std::unique_ptr<Object3d> object_;
};

} // namespace Engine
