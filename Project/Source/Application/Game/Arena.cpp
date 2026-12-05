#include "Arena.h"
#include <algorithm>
#include <cmath>
#include "ShooterConfig.h"
#include "../../Engine/DebugTools/DebugDraw.h"
#include "../../Engine/Math/TransformMatrix.h"

using namespace Engine;

namespace Shooter {

namespace {

constexpr float kTileSize = 4.0f;      // 地面の画像1枚が対応する長さ
constexpr float kRimThickness = 0.14f; // 光る線の太さ
constexpr float kFlashTime = 0.25f;    // 弾が当たった壁が、光ってから戻るまでの時間（秒）

const Vector4 kWallColor = { 0.06f, 0.08f, 0.18f, 1.0f };  // 壁の本体（暗い紺）
const Vector4 kRimColor = { 0.2f, 0.85f, 1.0f, 1.0f };     // 光る線（水色）
const Vector4 kRimFlashColor = { 1.0f, 1.0f, 1.0f, 1.0f }; // 弾が当たった瞬間の線（白）

// 光らせるモデル（光を受けず、色のまま明るく見える）を作る
std::unique_ptr<Model> CreateGlowBox(AssetFactory* assetFactory, const std::shared_ptr<ModelData>& boxData, const Vector4& color) {
	std::unique_ptr<Model> model = assetFactory->CreateModelInstance(boxData);
	model->SetColor(color);
	model->GetMaterial().SetEnableLighting(false);
	return model;
}

} // namespace

void Arena::Initialize(AssetFactory* assetFactory, const ArenaParams& size) {
	// 地面: 水平な板に、暗い紺に青い格子の画像を繰り返して貼る（光を受けず、画像の色のまま）
	groundTexture_ = assetFactory->LoadTexture("Resource/neon_grid.png");
	ground_ = assetFactory->CreateModelInstance(assetFactory->CreatePrimitiveModelData(PrimitiveType::kPlane));
	ground_->SetTextureHandle(groundTexture_.gpuHandle);
	ground_->SetColor(Vector4{ 1.0f, 1.0f, 1.0f, 1.0f });
	ground_->GetMaterial().SetEnableLighting(false);

	// 壁: 判定の大きさに合わせた、暗い箱。内側の上の縁と、床との境目に、光る線を引く
	auto boxData = assetFactory->CreatePrimitiveModelData(PrimitiveType::kBox);
	for (int i = 0; i < kWallCount; ++i) {
		wallModels_[i] = CreateGlowBox(assetFactory, boxData, kWallColor);
		topRims_[i] = CreateGlowBox(assetFactory, boxData, kRimColor);
		baseRims_[i] = CreateGlowBox(assetFactory, boxData, kRimColor);
	}

	Resize(size);
}

void Arena::Resize(const ArenaParams& size) {
	halfExtent_ = Vector2{ size.halfWidth, size.halfDepth };
	Layout();
}

void Arena::Layout() {
	const float halfW = halfExtent_.x;
	const float halfD = halfExtent_.y;
	const float thick = Config::kWallThickness;
	const float height = Config::kWallHeight;

	// 壁の判定（AABB）。アリーナの内側の外周に、厚みを持たせて4枚置く（角で隙間ができないよう、左右の壁を長くする）
	walls_[0] = AABB{ Vector3{ -halfW - thick, 0.0f, -halfD - thick }, Vector3{ halfW + thick, height, -halfD } }; // 手前
	walls_[1] = AABB{ Vector3{ -halfW - thick, 0.0f, halfD }, Vector3{ halfW + thick, height, halfD + thick } };   // 奥
	walls_[2] = AABB{ Vector3{ -halfW - thick, 0.0f, -halfD }, Vector3{ -halfW, height, halfD } };                 // 左
	walls_[3] = AABB{ Vector3{ halfW, 0.0f, -halfD }, Vector3{ halfW + thick, height, halfD } };                   // 右

	// 地面: アリーナの大きさに広げ、1枚の画像が kTileSize の長さに対応するよう、UVを拡大する
	ground_->GetScale() = Vector3{ halfW * 2.0f, 1.0f, halfD * 2.0f };
	ground_->GetMaterial().GetUVTransform() = MakeScaleMatrix(Vector3{ halfW * 2.0f / kTileSize, halfD * 2.0f / kTileSize, 1.0f });

	// 壁の見た目: 判定の大きさに合わせる
	for (int i = 0; i < kWallCount; ++i) {
		wallModels_[i]->GetTranslate() = (walls_[i].min + walls_[i].max) * 0.5f;
		wallModels_[i]->GetScale() = walls_[i].max - walls_[i].min;
	}

	// 光る線: 壁の内側の面に沿って、上の縁と、床との境目に置く（並びは walls_ と同じ: 手前・奥・左・右）
	const float t = kRimThickness;
	const Vector3 centers[kWallCount] = {
		{ 0.0f, 0.0f, -halfD }, { 0.0f, 0.0f, halfD }, { -halfW, 0.0f, 0.0f }, { halfW, 0.0f, 0.0f },
	};
	const Vector3 sizes[kWallCount] = {
		{ halfW * 2.0f + t, t, t }, { halfW * 2.0f + t, t, t }, { t, t, halfD * 2.0f + t }, { t, t, halfD * 2.0f + t },
	};
	for (int i = 0; i < kWallCount; ++i) {
		topRims_[i]->GetTranslate() = centers[i] + Vector3{ 0.0f, height, 0.0f };
		topRims_[i]->GetScale() = sizes[i];
		baseRims_[i]->GetTranslate() = centers[i] + Vector3{ 0.0f, t * 0.25f, 0.0f };
		baseRims_[i]->GetScale() = Vector3{ sizes[i].x, t * 0.5f, sizes[i].z };
	}
	SyncRimColors();
}

void Arena::Update(float deltaTime) {
	for (float& flash : flash_) {
		flash = (std::max)(0.0f, flash - deltaTime / kFlashTime);
	}
	SyncRimColors();
}

void Arena::FlashNear(const Vector3& point) {
	// 内側の面までの距離が、最も近い壁（並びは walls_ と同じ: 手前・奥・左・右）
	const float distances[kWallCount] = {
		std::abs(point.z + halfExtent_.y), std::abs(point.z - halfExtent_.y), std::abs(point.x + halfExtent_.x), std::abs(point.x - halfExtent_.x),
	};
	int nearest = 0;
	for (int i = 1; i < kWallCount; ++i) {
		if (distances[i] < distances[nearest]) {
			nearest = i;
		}
	}
	flash_[nearest] = 1.0f;
	SyncRimColors();
}

void Arena::SyncRimColors() {
	for (int i = 0; i < kWallCount; ++i) {
		const float f = flash_[i];
		const Vector4 color = {
			kRimColor.x + (kRimFlashColor.x - kRimColor.x) * f,
			kRimColor.y + (kRimFlashColor.y - kRimColor.y) * f,
			kRimColor.z + (kRimFlashColor.z - kRimColor.z) * f,
			1.0f,
		};
		topRims_[i]->SetColor(color);
		baseRims_[i]->SetColor(color);
	}
}

Vector3 Arena::ClampInside(const Vector3& position, float margin) const {
	const float limitX = (std::max)(0.0f, halfExtent_.x - margin);
	const float limitZ = (std::max)(0.0f, halfExtent_.y - margin);
	return Vector3{ (std::clamp)(position.x, -limitX, limitX), position.y, (std::clamp)(position.z, -limitZ, limitZ) };
}

void Arena::Draw(const Matrix4x4& viewProjection) {
	ground_->Draw(viewProjection);
	for (int i = 0; i < kWallCount; ++i) {
		wallModels_[i]->Draw(viewProjection);
		topRims_[i]->Draw(viewProjection);
		baseRims_[i]->Draw(viewProjection);
	}
}

Vector3 Arena::ResolveCapsule(Capsule& capsule) const {
	Vector3 total = { 0.0f, 0.0f, 0.0f };
	// 1枚の壁から押し戻されたら、別の壁（角）にめり込むことがあるので、数回繰り返す
	for (int iteration = 0; iteration < 4; ++iteration) {
		bool pushed = false;
		for (const AABB& wall : walls_) {
			Contact3D contact = Collide(capsule, wall);
			if (!contact.hit) {
				continue;
			}
			// 水平方向だけ押し戻す（壁は垂直なので、上下には動かさない）
			Vector3 push = Vector3{ contact.normal.x, 0.0f, contact.normal.z } * contact.depth;
			capsule.segment.start += push;
			capsule.segment.end += push;
			total += push;
			pushed = true;
		}
		if (!pushed) {
			break;
		}
	}
	return total;
}

Vector2 Arena::GetHalfExtent() const {
	return halfExtent_;
}

void Arena::DrawDebug(DebugDraw& debugDraw) const {
	for (const AABB& wall : walls_) {
		debugDraw.Draw(wall, DebugColor::kGray);
	}
}

} // namespace Shooter
