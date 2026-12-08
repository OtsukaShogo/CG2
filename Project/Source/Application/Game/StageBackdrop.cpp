#include "StageBackdrop.h"
#include "../../Engine/Core/Framework.h"
#include "../../Engine/3D/CameraManager.h"

using namespace Engine;

namespace Shooter {

void StageBackdrop::Initialize(Framework* framework, const ArenaParams& arena, const Vector3& focus, float pitch, float distance) {
	framework_ = framework;
	arena_.Initialize(framework->GetAssetFactory(), arena);

	// 斜めから見るので、光は、手前上から奥へ向かう向きにして、箱の側面にも陰影が出るようにする（ゲームと同じ）
	framework->GetObject3dCommon()->GetLight().GetDirectionalLight()->direction = Normalize(Vector3{ -0.4f, -1.0f, 0.6f });

	CameraManager* cameraMgr = framework->GetCameraManager();
	Camera* camera = cameraMgr->GetCamera();
	CameraController* controller = cameraMgr->GetController();
	savedProjection_ = camera->GetProjectionType();
	savedOrthoHeight_ = camera->GetOrthoHeight();
	savedTranslate_ = camera->GetTranslate();
	camera->SetProjectionType(ProjectionType::kPerspective);

	controller->ClearBounds();
	controller->GetPitch() = pitch;
	controller->GetYaw() = 0.0f;
	controller->GetDistance() = distance;
	controller->GetFollowSpeed() = 0.0f; // 見る点の動きに、遅れずについていく
	controller->GetOffset() = Vector3{ 0.0f, 0.0f, 0.0f };
	controller->SetTargetPosition(focus);
	controller->SetEnabled(true);
	controller->Snap();
}

void StageBackdrop::SetFocus(const Vector3& focus) {
	framework_->GetCameraManager()->GetController()->SetTargetPosition(focus);
}

void StageBackdrop::SetYaw(float yaw) {
	framework_->GetCameraManager()->GetController()->GetYaw() = yaw;
}

void StageBackdrop::Update(float deltaTime) {
	framework_->GetCameraManager()->GetController()->Update(deltaTime);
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
	CameraManager* cameraMgr = framework_->GetCameraManager();
	CameraController* controller = cameraMgr->GetController();
	controller->SetTarget(nullptr);
	controller->SetEnabled(false);
	controller->ClearBounds();
	Camera* camera = cameraMgr->GetCamera();
	camera->SetProjectionType(savedProjection_);
	camera->GetOrthoHeight() = savedOrthoHeight_;
	camera->GetTranslate() = savedTranslate_;
	camera->SetRotation(Vector3{ 0.0f, 0.0f, 0.0f });
	camera->Update();
}

} // namespace Shooter
