#include "StageBackdrop.h"
#include "Core/Framework.h"
#include "3D/CameraManager.h"

using namespace Engine;

namespace Shooter {

void StageBackdrop::Initialize(Framework* framework, const ArenaParams& arena, const Vector3& focus, float pitch, float distance) {
	framework_ = framework;
	arena_.Initialize(framework->GetAssetFactory(), arena);

	// 斜めから見るので、光は、手前上から奥へ向かう向きにして、箱の側面にも陰影が出るようにする（ゲームと同じ）
	framework->GetObject3dCommon()->GetLight().GetDirectionalLight()->direction = Normalize(Vector3{ -0.4f, -1.0f, 0.6f });

	// 背景専用のカメラを作り、今のカメラにする（透視投影）
	CameraManager* cameraMgr = framework->GetCameraManager();
	cameraHandle_ = cameraMgr->CreateCamera("Backdrop");
	Camera* camera = cameraMgr->GetCamera(cameraHandle_);
	camera->SetProjectionType(ProjectionType::kPerspective);

	cameraController_.Initialize(camera);
	cameraController_.GetPitch() = pitch;
	cameraController_.GetYaw() = 0.0f;
	cameraController_.GetDistance() = distance;
	cameraController_.GetFollowSpeed() = 0.0f; // 見る点の動きに、遅れずについていく
	cameraController_.GetOffset() = Vector3{ 0.0f, 0.0f, 0.0f };
	cameraController_.SetTargetPosition(focus);
	cameraController_.SetEnabled(true);
	cameraController_.Snap();

	cameraMgr->SetActiveCamera(cameraHandle_);
}

void StageBackdrop::SetFocus(const Vector3& focus) {
	cameraController_.SetTargetPosition(focus);
}

void StageBackdrop::SetYaw(float yaw) {
	cameraController_.GetYaw() = yaw;
}

void StageBackdrop::Update(float deltaTime) {
	cameraController_.Update(deltaTime);
	arena_.Update(deltaTime);
}

void StageBackdrop::Draw() {
	framework_->GetObject3dCommon()->PreDraw(BlendMode::kNone);
	arena_.Draw();
}

void StageBackdrop::Finalize() {
	if (!framework_) {
		return;
	}
	// 背景のカメラを削除する（今のカメラは、自動で前のカメラに戻る）
	cameraController_.Initialize(nullptr);
	framework_->GetCameraManager()->RemoveCamera(cameraHandle_);
	cameraHandle_ = CameraHandle{};
}

} // namespace Shooter
