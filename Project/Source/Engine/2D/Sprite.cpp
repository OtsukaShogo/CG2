#include "Sprite.h"
#include <cassert>
#include "SpriteCommon.h"
#include "Math/TransformMatrix.h"
#include "Core/PipelineStateManager.h"
#include "Graphics/ConstantBufferAllocator.h"
#include "Editor/InspectorUtil.h"
#include "Serialization/Json.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

Sprite::Sprite() {
	uvTransform_ = MakeIdentity4x4();
}

Sprite::~Sprite() {}

std::unique_ptr<Sprite> Sprite::Create(SpriteCommon* common, float width, float height) {
	auto sprite = std::make_unique<Sprite>();
	sprite->Initialize(common, common->GetDefaultTexture());
	sprite->SetSize({ width, height });
	return sprite;
}

std::unique_ptr<Sprite> Sprite::Create(SpriteCommon* common, const TextureHandle& texture) {
	auto sprite = std::make_unique<Sprite>();
	sprite->Initialize(common, texture);
	return sprite;
}

void Sprite::Initialize(SpriteCommon* common, const TextureHandle& texture) {
	assert(common != nullptr);
	common_ = common;
	material_.SetEnableLighting(false);
	texture_ = texture;
	AdjustTextureSize();
}

void Sprite::SetTexture(const TextureHandle& texture) {
	texture_ = texture;
	textureLeftTop_ = { 0.0f, 0.0f };
	textureSize_ = GetTextureResourceSize();
}

void Sprite::AdjustTextureSize() {
	textureLeftTop_ = { 0.0f, 0.0f };
	textureSize_ = GetTextureResourceSize();
	size_ = textureSize_;
}

Vector2 Sprite::GetTextureResourceSize() const {
	if (!texture_.IsValid()) {
		return { 1.0f, 1.0f };
	}
	return { static_cast<float>(texture_.width), static_cast<float>(texture_.height) };
}

Matrix4x4 Sprite::MakeWorldMatrix() const {
	// メッシュは左上原点の1x1。先にアンカーポイントぶんずらしてから拡大・回転・移動するので、
	// アンカーポイントが position に来て、そこを中心に回る
	const Matrix4x4 anchorMatrix = MakeTranslateMatrix({ -anchorPoint_.x, -anchorPoint_.y, 0.0f });
	const Matrix4x4 affineMatrix = MakeAffineMatrix(
		{ size_.x, size_.y, 1.0f },
		{ 0.0f, 0.0f, rotation_ },
		{ position_.x, position_.y, 0.0f });
	return Multiply(anchorMatrix, affineMatrix);
}

Matrix4x4 Sprite::MakeUVMatrix() const {
	// 反転: 0～1の範囲で u → 1-u（v も同様）。裏返しのポリゴンにはしないので、カリングで消えない
	const Matrix4x4 flipMatrix = Multiply(
		MakeScaleMatrix({ isFlipX_ ? -1.0f : 1.0f, isFlipY_ ? -1.0f : 1.0f, 1.0f }),
		MakeTranslateMatrix({ isFlipX_ ? 1.0f : 0.0f, isFlipY_ ? 1.0f : 0.0f, 0.0f }));

	// 切り出し: 0～1 を、テクスチャ上の [左上, 左上+大きさ] に対応させる
	const Vector2 resourceSize = GetTextureResourceSize();
	const Matrix4x4 rectMatrix = Multiply(
		MakeScaleMatrix({ textureSize_.x / resourceSize.x, textureSize_.y / resourceSize.y, 1.0f }),
		MakeTranslateMatrix({ textureLeftTop_.x / resourceSize.x, textureLeftTop_.y / resourceSize.y, 0.0f }));

	// 追加のUV変換 → 反転 → 切り出し の順に掛かる
	return Multiply(Multiply(uvTransform_, flipMatrix), rectMatrix);
}

void Sprite::Draw() {
	if (!isVisible_) {
		return;
	}

	ID3D12GraphicsCommandList* commandList = common_->GetCommandList();
	ConstantBufferAllocator& constantBuffers = common_->GetConstantBuffers();

	const Matrix4x4 worldMatrix = MakeWorldMatrix();
	TransformationMatrix wvp;
	wvp.WVP = Multiply(worldMatrix, common_->GetViewProjection());
	wvp.World = worldMatrix;
	commandList->SetGraphicsRootConstantBufferView(static_cast<UINT>(PipelineStateManager::RootParameter::kWVP), constantBuffers.Upload(wvp));

	material_.SetColor(color_);
	material_.GetUVTransform() = MakeUVMatrix();
	material_.SetTextureHandle(texture_.gpuHandle);
	material_.Bind(commandList, constantBuffers);

	common_->GetQuad().Draw(commandList);
}

void Sprite::OnInspect(InspectorFields& fields) {
	fields.Bool("Visible", isVisible_);
	fields.Float2("Position", position_, 1.0f);
	fields.Angle("Rotation", rotation_);
	fields.Float2("Size", size_, 1.0f);
	fields.Float2("Anchor Point", anchorPoint_, 0.01f);
	fields.Color("Color", color_);
	fields.Bool("Flip X", isFlipX_);
	fields.Bool("Flip Y", isFlipY_);
	fields.Float2("Texture Left Top", textureLeftTop_, 1.0f);
	fields.Float2("Texture Size", textureSize_, 1.0f);
}

} // namespace Engine
