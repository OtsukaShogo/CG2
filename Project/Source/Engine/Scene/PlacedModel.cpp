#include "PlacedModel.h"

#include "3D/Model.h"
#include "Asset/AssetFactory.h"
#include "Asset/ModelManager.h"
#include "Graphics/PrimitiveMesh.h"

namespace Engine {

PlacedModel::PlacedModel() = default;
PlacedModel::~PlacedModel() = default;

void PlacedModel::OnCreated() {
	ApplyAssets();
}

void PlacedModel::SetModelPath(const std::string& path) {
	modelPath_ = path;
	ApplyAssets();
}

void PlacedModel::OnProperties(InspectorFields& fields) {
	fields.Model("Model", modelPath_);
	fields.Texture("Texture", texturePath_);
	fields.Color("Color", color_);
	fields.Bool("Enable Lighting", lighting_);
	fields.Float("Shininess", shininess_, 0.5f, 1.0f, 1000.0f);
	// トゥーン（VRM の MToon の部分だけに効く）
	fields.Float("Toon Shade Shift", toonShadeShift_, 0.01f, -1.0f, 1.0f);
	fields.Color("Toon Shade Color", toonShadeColor_);
}

void PlacedModel::OnPropertiesChanged() {
	ApplyAssets();
}

void PlacedModel::ApplyAssets() {
	AssetFactory* assets = GetContext().assets;
	if (assets == nullptr) {
		return;
	}
	ModelManager* models = assets->GetModelManager();
	const bool modelChanged = object_ == nullptr || modelPath_ != loadedModelPath_;
	if (modelChanged) {
		// モデル（空なら箱）。読み込めなかったときは、ModelManager が球で代わりにする
		std::shared_ptr<Model> model = modelPath_.empty() ? models->GetPrimitive(PrimitiveType::kBox) : models->LoadModel(modelPath_);
		if (object_ == nullptr) {
			object_ = assets->CreateObject3d(model);
		} else {
			object_->SetModel(model);
		}
		loadedModelPath_ = modelPath_;
	}
	if (modelChanged || texturePath_ != loadedTexturePath_) {
		// テクスチャ（空ならモデルのもの）
		const TextureHandle texture = texturePath_.empty() ? object_->GetModel()->GetTexture() : assets->LoadTexture(texturePath_);
		object_->SetTextureHandle(texture.gpuHandle);
		loadedTexturePath_ = texturePath_;
	}
}

void PlacedModel::Sync() const {
	if (object_ == nullptr) {
		return;
	}
	const WorldTransform& transform = GetTransform();
	object_->GetTranslate() = transform.translate;
	object_->GetRotate() = transform.rotate;
	object_->GetScale() = transform.scale;
	object_->SetColor(color_);
	object_->GetMaterial().SetEnableLighting(lighting_);
	object_->GetMaterial().GetShininess() = shininess_;
	object_->SetToonShade(toonShadeShift_, toonShadeColor_);
}

void PlacedModel::Draw() {
	if (object_ == nullptr) {
		return;
	}
	Sync();
	object_->Draw();
}

std::optional<InspectorBounds> PlacedModel::GetInspectorBounds() const {
	if (object_ == nullptr) {
		return PlacedObject::GetInspectorBounds();
	}
	Sync();
	return object_->GetInspectorBounds();
}

} // namespace Engine
