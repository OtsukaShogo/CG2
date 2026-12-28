#include "DebugCamera.h"
#include "Input/Input.h"

namespace Engine {

void DebugCamera::Initialize(const Input* input) {
	input_ = input;
	camera_.Initialize();
}

void DebugCamera::Update(bool acceptInput) {
	if (!acceptInput) {
		camera_.Update();
		return;
	}

	const Keyboard& keyboard = input_->GetKeyboard();
	const Mouse& mouse = input_->GetMouse();
	Vector3 translate = camera_.GetTranslate(); // 動かした位置は、最後に SetTranslate で戻す

	bool rightButtonPushed = mouse.PushButton(MouseButton::kRight);

	// 右ドラッグで回転を累積
	if (rightButtonPushed) {
		float deltaX = mouse.GetDeltaY() * kRotateSpeed;
		float deltaY = mouse.GetDeltaX() * kRotateSpeed;
		camera_.AddRotation(deltaX, deltaY);
	}

	// 回転行列から右・上・前ベクトルを取得して移動に使用
	const Matrix4x4& rot = camera_.GetRotateMatrix();
	Vector3 right = { rot.m[0][0], rot.m[0][1], rot.m[0][2] };
	Vector3 up = { rot.m[1][0], rot.m[1][1], rot.m[1][2] };
	Vector3 forward = { rot.m[2][0], rot.m[2][1], rot.m[2][2] };

	// 右クリック押し込み中はWASDで上下左右に移動（Unityのシーンビュー操作と同様）
	if (rightButtonPushed) {
		if (keyboard.PushKey(DIK_W)) { translate.x += up.x * kMoveSpeed; translate.y += up.y * kMoveSpeed; translate.z += up.z * kMoveSpeed; }
		if (keyboard.PushKey(DIK_S)) { translate.x -= up.x * kMoveSpeed; translate.y -= up.y * kMoveSpeed; translate.z -= up.z * kMoveSpeed; }
		if (keyboard.PushKey(DIK_A)) { translate.x -= right.x * kMoveSpeed; translate.y -= right.y * kMoveSpeed; translate.z -= right.z * kMoveSpeed; }
		if (keyboard.PushKey(DIK_D)) { translate.x += right.x * kMoveSpeed; translate.y += right.y * kMoveSpeed; translate.z += right.z * kMoveSpeed; }
	}

	// ホイール回転で前後移動（カメラの向き方向）
	long wheel = mouse.GetDeltaWheel();
	if (wheel != 0) {
		float step = wheel * kZoomSpeed;
		translate.x += forward.x * step;
		translate.y += forward.y * step;
		translate.z += forward.z * step;
	}

	// ホイール押し込み（中ボタン）ドラッグで上下左右に平行移動
	if (mouse.PushButton(MouseButton::kMiddle)) {
		float dx = mouse.GetDeltaX() * kPanSpeed;
		float dy = mouse.GetDeltaY() * kPanSpeed;
		translate.x -= right.x * dx - up.x * dy;
		translate.y -= right.y * dx - up.y * dy;
		translate.z -= right.z * dx - up.z * dy;
	}

	camera_.SetTranslate(translate);
	camera_.Update();
}

void DebugCamera::SetPose(const Vector3& translate, const Vector3& rotate) {
	camera_.SetTranslate(translate);
	camera_.SetRotate(rotate);
	camera_.Update();
}

void DebugCamera::Focus(const Vector3& target, float distance) {
	const Matrix4x4& rot = camera_.GetRotateMatrix();
	const Vector3 forward = { rot.m[2][0], rot.m[2][1], rot.m[2][2] };
	camera_.SetTranslate(target - forward * distance);
	camera_.Update();
}

} // namespace Engine