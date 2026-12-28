#include "Camera.h"
#include "Math/TransformMatrix.h"
#include "Core/WinApp.h"
#include "Editor/InspectorUtil.h"
#include "Serialization/Json.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする
#include <cmath>

namespace Engine {

// 各メンバーの初期値（宣言の順に初期化されるので、行列はその材料より後で作る）
Camera::Camera()
    : rotate_({ 0.0f, 0.0f, 0.0f })
    , translate_({ 0.0f, 0.0f, -10.0f })
    , rotateMatrix_(Multiply(Multiply(MakeRotateXMatrix(rotate_.x), MakeRotateYMatrix(rotate_.y)), MakeRotateZMatrix(rotate_.z)))
    , worldMatrix_(MakeAffineMatrix({ 1.0f, 1.0f, 1.0f }, rotate_, translate_))
    , viewMatrix_(Inverse(worldMatrix_))
    , fovY_(0.45f)
    , aspectRatio_(float(WinApp::kClientWidth) / float(WinApp::kClientHeight))
    , nearClip_(0.1f)
    , farClip_(100.0f)
    , projMatrix_(MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_))
    , viewProjection_(Multiply(viewMatrix_, projMatrix_))
    , inverseViewProjection_(Inverse(viewProjection_))
    , projectionType_(ProjectionType::kPerspective)
    , orthoHeight_(10.0f)
{}

Camera::~Camera(){}

void Camera::Initialize() {
	Update();
}

// オイラー角に加算する（上下は X 軸、左右は Y 軸まわり。Z 軸まわりのねじれは溜まらない）
void Camera::AddRotation(float deltaX, float deltaY) {
    rotate_.x += deltaX;
    rotate_.y += deltaY;
    UpdateRotateMatrix();
}

void Camera::SetRotate(const Vector3& rotate) {
    rotate_ = rotate;
    UpdateRotateMatrix();
}

// オイラー角から回転行列を作り直す（X → Y → Z の順に回す）
void Camera::UpdateRotateMatrix() {
    rotateMatrix_ = Multiply(Multiply(MakeRotateXMatrix(rotate_.x), MakeRotateYMatrix(rotate_.y)), MakeRotateZMatrix(rotate_.z));
}

void Camera::Update() {
    // カメラのワールド行列（回転 × 平行移動。スケールは 1）
    UpdateRotateMatrix();
    worldMatrix_ = MakeAffineMatrix({ 1.0f, 1.0f, 1.0f }, rotate_, translate_);

    // ビュー行列（カメラのワールド行列の逆行列）
    viewMatrix_ = Inverse(worldMatrix_);

    // プロジェクション行列
    if (projectionType_ == ProjectionType::kOrthographic) {
        // 画面中心が原点、上が+Y（ワールド単位で orthoHeight_ の高さを映す）
        float halfHeight = orthoHeight_ * 0.5f;
        float halfWidth = halfHeight * aspectRatio_;
        projMatrix_ = MakeOrthographicMatrix(-halfWidth, halfHeight, halfWidth, -halfHeight, nearClip_, farClip_);
    } else {
        projMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
    }

    viewProjection_ = Multiply(viewMatrix_, projMatrix_);
    inverseViewProjection_ = Inverse(viewProjection_);
}

Ray Camera::ScreenToRay(const Vector2& screenPos) const {
    // スクリーン座標 → NDC（x,yは-1〜1、yは上が+）
    float ndcX = screenPos.x / float(WinApp::kClientWidth) * 2.0f - 1.0f;
    float ndcY = 1.0f - screenPos.y / float(WinApp::kClientHeight) * 2.0f;

    // ニア面(z=0)とファー面(z=1)上の点をワールドへ戻し、その2点を結ぶ線を視線とする
    Vector3 nearPoint = Transform({ ndcX, ndcY, 0.0f }, inverseViewProjection_);
    Vector3 farPoint = Transform({ ndcX, ndcY, 1.0f }, inverseViewProjection_);

    Vector3 dir = { farPoint.x - nearPoint.x, farPoint.y - nearPoint.y, farPoint.z - nearPoint.z };
    float length = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
    if (length > 0.0f) {
        dir = dir * (1.0f / length);
    }

    return { nearPoint, dir };
}

bool Camera::ScreenToWorldOnPlane(const Vector2& screenPos, float planeY, Vector3* outPoint) const {
    Ray ray = ScreenToRay(screenPos);

    // 視線が水平面と（ほぼ）平行なら交差しない
    constexpr float kEpsilon = 1e-6f;
    if (std::fabs(ray.direction.y) < kEpsilon) {
        return false;
    }

    float t = (planeY - ray.origin.y) / ray.direction.y;
    // 面が視線の後ろ側にある
    if (t < 0.0f) {
        return false;
    }

    *outPoint = ray.origin + ray.direction * t;
    return true;
}

Vector2 Camera::WorldToScreen(const Vector3& worldPos) const {
    Vector3 ndc = Transform(worldPos, viewProjection_);
    return {
        (ndc.x * 0.5f + 0.5f) * float(WinApp::kClientWidth),
        (1.0f - (ndc.y * 0.5f + 0.5f)) * float(WinApp::kClientHeight),
    };
}

std::optional<InspectorBounds> Camera::GetInspectorBounds() const {
	// カメラの位置に、小さな箱（奥行き方向に少し長い）を出す
	InspectorBounds bounds;
	bounds.min = { -0.3f, -0.2f, -0.4f };
	bounds.max = { 0.3f, 0.2f, 0.4f };
	bounds.world = worldMatrix_;
	return bounds;
}

void Camera::OnInspect(InspectorFields& fields) {
	fields.Position("Translate", translate_);
	fields.Rotation("Rotate", rotate_);
	static constexpr const char* kProjectionNames[] = { "Perspective", "Orthographic" };
	int projection = static_cast<int>(projectionType_);
	fields.Enum("Projection", projection, kProjectionNames, 2);
	projectionType_ = static_cast<ProjectionType>(projection);
	// 表示するときは、今の投影で使う方だけ出す（保存・読み込みは、両方）
	if (!fields.IsDrawing() || projectionType_ == ProjectionType::kPerspective) {
		fields.Angle("FovY", fovY_, 5.0f, 170.0f);
	}
	if (!fields.IsDrawing() || projectionType_ == ProjectionType::kOrthographic) {
		fields.Float("Ortho Height", orthoHeight_, 0.1f, 0.1f, 1000.0f);
	}
	fields.Float("Near Clip", nearClip_, 0.01f, 0.001f, farClip_);
	fields.Float("Far Clip", farClip_, 1.0f, nearClip_, 100000.0f);
}

void Camera::OnInspectorChanged() {
	UpdateRotateMatrix(); // 回転（rotate_）から、回転行列を作り直す
}

} // namespace Engine