#include "PlacementScene.h"

#include "PlacedCamera.h"
#include "Core/Framework.h"
#include "3D/CameraManager.h"
#include "3D/Object3dCommon.h"
#include "Math/Vector3.h"

namespace Engine {

namespace {

// 置いたカメラがないときの、既定のカメラ（少し上から、原点を見下ろす）
const Vector3 kDefaultCameraTranslate = { 0.0f, 6.0f, -15.0f };
const Vector3 kDefaultCameraRotate = { 0.35f, 0.0f, 0.0f };

// 光の向き（カメラの後ろの、少し右の上から当てる。人の形のモデルの正面が明るくなるように）
const Vector3 kLightDirection = { -0.3f, -0.6f, 0.75f };

} // namespace

void PlacementScene::Initialize() {
	CameraManager* cameras = GetFramework()->GetCameraManager();
	camera_ = cameras->CreateCamera("Placement");
	cameras->SetActiveCamera(camera_);
	ApplyCamera();

	// 光（エディタの「Light」で変えられ、Ctrl+S でシーンごとに保存される）
	Light& light = GetFramework()->GetObject3dCommon()->GetLight();
	light.GetDirectionalLight()->direction = Normalize(kLightDirection);
	AddToEditor("DirectionalLight", &light, "Light");
}

void PlacementScene::ApplyCamera() {
	Camera* camera = GetFramework()->GetCameraManager()->GetCamera(camera_);
	if (camera == nullptr) {
		return;
	}
	const std::vector<PlacedCamera*> placed = GetPlacedObjects<PlacedCamera>();
	if (!placed.empty()) {
		const PlacedCamera* source = placed.front();
		camera->SetTranslate(source->GetTransform().translate);
		camera->SetRotate(source->GetTransform().rotate);
		camera->SetFovY(source->fovY_);
		camera->SetNearClip(source->nearClip_);
		camera->SetFarClip(source->farClip_);
	} else {
		camera->SetTranslate(kDefaultCameraTranslate);
		camera->SetRotate(kDefaultCameraRotate);
	}
	camera->Update();
}

void PlacementScene::Update() {
	UpdatePlacedObjects();
	ApplyCamera(); // エディタで動かしたカメラも、すぐ反映する
}

void PlacementScene::Draw([[maybe_unused]] ID3D12GraphicsCommandList* commandList) {
	GetFramework()->GetObject3dCommon()->PreDraw(BlendMode::kNone);
	DrawPlacedObjects();
}

void PlacementScene::Finalize() {
	GetFramework()->GetCameraManager()->RemoveCamera(camera_);
	camera_ = CameraHandle{};
}

} // namespace Engine
