#include "TitleScene.h"

#include <cmath>

#include "Core/Framework.h"
#include "Core/WinApp.h"
#include "3D/CameraManager.h"
#include "Input/Input.h"
#include "Game/GameAudio.h"
#include "Game/GameInput.h"
#include "Game/GameParams.h"
#include "Game/ShooterConfig.h"

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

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

} // namespace

const Shooter::GameParams& TitleScene::Params() const {
	return context_.params->Current();
}

void TitleScene::Initialize() {
	Framework* framework = GetFramework();
	AssetFactory* assetFactory = framework->GetAssetFactory();

	// 背景: ゲームと同じステージ。自機を大きく映す、斜め上からの透視投影のカメラ
	backdrop_.Initialize(framework, Params().arena, Vector3{ 0.0f, kShipCenterHeight, 0.0f }, kCameraPitch, kCameraDistance);

	// 自機: アリーナの中央に置き、弾をすべて持った状態で見せる
	ship_.Initialize(assetFactory, Vector3{ 0.0f, 0.0f, 0.0f }, &Params());
	ship_.SetWeaponState(Params().shot.maxBullets, Params().shot.maxBullets, Shooter::WeaponLight::kReady);

	// タイトルと、選択肢（文字は、画像）
	logo_ = CreateLabel(assetFactory, "Resource/UI/title_logo.png");
	PlaceCentered(*logo_, kLogoCenterY - logo_->GetSize().y * 0.5f);
	menu_.Initialize(assetFactory, context_.audio, { "Resource/UI/title_start.png", "Resource/UI/title_exit.png" }, kMenuTop, kMenuSpacing);

	context_.audio->PlayBgm(Shooter::BgmId::kTitle);
	fade_.Initialize(assetFactory, Shooter::Config::kFadeInTime);
}

void TitleScene::Update() {
	Framework* framework = GetFramework();
	const float deltaTime = framework->GetDeltaTime();
	Input* input = framework->GetInput();
	elapsed_ += deltaTime;

	// 選ぶ・決める（シーンの開始直後は、前のシーンの操作が効かないよう、受け付けない。決めたあとは、操作しない）
	const int decided = menu_.Update(deltaTime, input, !leaving_ && elapsed_ > Shooter::Config::kSceneInputLockTime);
	if (decided >= 0) {
		leaving_ = true;
		chosen_ = decided;
		fade_.StartFadeOut(Shooter::Config::kFadeOutTime);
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
	backdrop_.SetFocus(Vector3{ 0.0f, kShipCenterHeight - kBobHeight * std::sin(elapsed_ * kBobSpeed), 0.0f });
	backdrop_.Update(deltaTime);
}

void TitleScene::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Begin("Title");
	ImGui::Text("W/S / Up/Down / D-pad / Left stick : Select   Space / A : Decide");
	if (ImGui::Button("Open Demo Scene")) {
		ChangeScene("Demo");
	}
	ImGui::End();
#endif
}

void TitleScene::Draw(ID3D12GraphicsCommandList* commandList) {
	(void)commandList; // 3Dは Object3dCommon、スプライトは SpriteCommon が、今フレームのコマンドリストを使う
	Framework* framework = GetFramework();

	// 背景のステージと、自機
	backdrop_.Draw();
	ship_.Draw();

	// タイトルと選択肢
	framework->GetSpriteCommon()->PreDraw(BlendMode::kNormal);
	logo_->Draw();
	menu_.Draw();
	fade_.Draw(); // 暗転は、最後に重ねる
}

void TitleScene::Finalize() {
	// カメラは、シーンをまたいで残るので、設定を変えたままにならないようにする
	backdrop_.Finalize();
}
