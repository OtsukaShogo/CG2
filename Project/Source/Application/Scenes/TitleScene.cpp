#include "TitleScene.h"

#include <cmath>

#include "../../Engine/Core/Framework.h"
#include "../../Engine/Core/WinApp.h"
#include "../../Engine/3D/CameraManager.h"
#include "../../Engine/Input/Input.h"
#include "../Game/GameAudio.h"
#include "../Game/GameInput.h"
#include "../Game/GameParams.h"
#include "../Game/ShooterConfig.h"

#ifdef USE_IMGUI
#include "External/imgui/imgui.h"
#endif

using namespace Engine;

namespace {

// 配置（ピクセル。画面の上からの位置）
constexpr float kLogoCenterY = 118.0f;       // タイトルの中心
constexpr float kMenuTop = 520.0f;           // 最初の選択肢（START）の上端
constexpr float kMenuSpacing = 62.0f;        // 選択肢の間隔

// 自機の見せ方
constexpr float kShipSpinSpeed = 0.6f;       // 回る速さ（ラジアン/秒）
constexpr float kCameraPitch = 0.42f;        // 見下ろす角度（ラジアン）
constexpr float kCameraDistance = 5.0f;      // 自機の中心からの距離（近いほど、大きく映る）
constexpr float kShipCenterHeight = 0.95f;   // カメラが見る、自機の中心の高さ（自機は、弾の高さに浮かぶ）
constexpr float kBobHeight = 0.06f;          // 上下に、ゆっくり揺れる幅（浮いて見えるように）
constexpr float kBobSpeed = 1.6f;

// 文字の画像を読み、スプライトにする（位置は、あとで決める）
std::unique_ptr<Sprite> CreateLabel(AssetFactory* assetFactory, const char* path) {
	return assetFactory->CreateSprite(assetFactory->LoadTexture(path));
}

// スプライトを、横は画面の中央、縦は top の位置に置く
void PlaceCentered(Sprite& sprite, float top) {
	sprite.SetPosition(Vector2{ (static_cast<float>(WinApp::kClientWidth) - sprite.GetSize().x) * 0.5f, top });
}

// 調整値（アプリ全体で1つ。起動時に、ファイルから読んである）
const Shooter::GameParams& Params() {
	return Shooter::GameParamsStore::Get().Current();
}

} // namespace

void TitleScene::Initialize() {
	Framework* framework = GetFramework();
	AssetFactory* assetFactory = framework->GetAssetFactory();

	// 背景: ゲームと同じ、ネオンの床と壁
	arena_.Initialize(assetFactory, Params().arena);

	// 自機: アリーナの中央に置き、弾をすべて持った状態で見せる
	ship_.Initialize(assetFactory, Vector3{ 0.0f, 0.0f, 0.0f }, &Params());
	ship_.SetWeaponState(Params().shot.maxBullets, Params().shot.maxBullets, Shooter::WeaponLight::kReady);

	// 斜めから見るので、光は、手前上から奥へ向かう向きにして、箱の側面にも陰影が出るようにする（ゲームと同じ）
	framework->GetObject3dCommon()->GetLight().GetDirectionalLight()->direction = Normalize(Vector3{ -0.4f, -1.0f, 0.6f });
	SetupCamera();

	// タイトルと、選択肢（文字は、画像）
	logo_ = CreateLabel(assetFactory, "Resource/UI/title_logo.png");
	PlaceCentered(*logo_, kLogoCenterY - logo_->GetSize().y * 0.5f);
	menu_.Initialize(assetFactory, { "Resource/UI/title_start.png", "Resource/UI/title_exit.png" }, kMenuTop, kMenuSpacing);

	Shooter::GameAudio::Get().PlayBgm(Shooter::BgmId::kTitle);
	fade_.Initialize(assetFactory);
}

void TitleScene::SetupCamera() {
	CameraManager* cameraMgr = GetFramework()->GetCameraManager();
	Camera* camera = cameraMgr->GetCamera();
	CameraController* controller = cameraMgr->GetController();

	savedProjection_ = camera->GetProjectionType();
	savedOrthoHeight_ = camera->GetOrthoHeight();
	savedTranslate_ = camera->GetTranslate();
	camera->SetProjectionType(ProjectionType::kPerspective);

	controller->ClearBounds();
	controller->GetPitch() = kCameraPitch;
	controller->GetYaw() = 0.0f;
	controller->GetDistance() = kCameraDistance;
	controller->GetFollowSpeed() = 0.0f; // 揺れに、遅れずについていく
	controller->GetOffset() = Vector3{ 0.0f, 0.0f, 0.0f };
	controller->SetTargetPosition(Vector3{ 0.0f, kShipCenterHeight, 0.0f });
	controller->SetEnabled(true);
	controller->Snap();
}

void TitleScene::Update() {
	Framework* framework = GetFramework();
	const float deltaTime = framework->GetDeltaTime();
	Input* input = framework->GetInput();
	elapsed_ += deltaTime;

#ifdef USE_IMGUI
	ImGui::Begin("Title");
	ImGui::Text("W/S / Up/Down / D-pad / Left stick : Select   Space / A : Decide");
	if (ImGui::Button("Open Demo Scene")) {
		ChangeScene("Demo");
	}
	ImGui::End();
#endif

	// 選ぶ・決める（シーンの開始直後は、前のシーンの操作が効かないよう、受け付けない。決めたあとは、操作しない）
	const int decided = menu_.Update(deltaTime, input, !leaving_ && elapsed_ > Shooter::Config::kSceneInputLockTime);
	if (decided >= 0) {
		leaving_ = true;
		chosen_ = decided;
		fade_.StartFadeOut();
	}
	fade_.Update(deltaTime);
	if (leaving_ && fade_.IsFadeOutFinished()) {
		if (chosen_ == kMenuExit) {
			framework->RequestEnd(); // アプリを終える
		} else {
			ChangeScene("Tutorial"); // まずチュートリアル。終えたら、ゲームへ進む
		}
	}

	// 自機: ゆっくり回し、上下に揺らす（カメラの見る位置を、逆に揺らして、自機が浮いて見えるように）
	shipYaw_ += kShipSpinSpeed * deltaTime;
	ship_.SetYaw(shipYaw_);
	CameraController* controller = framework->GetCameraManager()->GetController();
	controller->SetTargetPosition(Vector3{ 0.0f, kShipCenterHeight - kBobHeight * std::sin(elapsed_ * kBobSpeed), 0.0f });
	controller->Update(deltaTime);
	arena_.Update(deltaTime);
}

void TitleScene::Draw(ID3D12GraphicsCommandList* commandList) {
	(void)commandList; // 3Dは Object3dCommon、スプライトは SpriteCommon が、今フレームのコマンドリストを使う
	Framework* framework = GetFramework();

	// 背景の床と、自機
	framework->GetObject3dCommon()->PreDraw(BlendMode::kNone);
	arena_.Draw();
	ship_.Draw();

	// タイトルと選択肢
	framework->GetSpriteCommon()->PreDraw(BlendMode::kNormal);
	logo_->Draw();
	menu_.Draw();
	fade_.Draw(); // 暗転は、最後に重ねる
}

void TitleScene::Finalize() {
	// カメラは、シーンをまたいで残るので、設定を変えたままにならないようにする
	CameraManager* cameraMgr = GetFramework()->GetCameraManager();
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
