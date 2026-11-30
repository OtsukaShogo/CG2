#include "DemoScene.h"

#include "../../Engine/Core/Framework.h"
#include "../../Engine/3D/CameraManager.h"
#include "../../Engine/Input/Input.h"
#include "../../Engine/Math/TransformMatrix.h"

#ifdef USE_IMGUI
#include "External/imgui/imgui.h"
#endif

using namespace Engine;

void DemoScene::Initialize() {
	Framework* framework = GetFramework();
	AssetFactory* assetFactory = framework->GetAssetFactory();

	// === テクスチャ ===
	tex_ = assetFactory->LoadTexture("Resource/uvChecker.png");
	sphereTex_ = assetFactory->LoadTexture("Resource/monsterBall.png");

	// === 音声 ===
	AudioManager* audio = framework->GetAudio();
	soundData1_ = audio->LoadWave("Resource/Alarm01.wav");
	voice1_ = audio->Play(soundData1_);

	// === スプライト ===
	sprite_ = assetFactory->CreateSprite(tex_); // テクスチャと同じ大きさで作られる
	sprite_->SetSize(Vector2{ 640.0f, 360.0f });
	sprite_->SetVisible(false);                // 球の確認の邪魔にならないよう、ImGuiで表示を切り替える

	// === 球（鏡面反射の確認用） ===
	sphereModelData_ = assetFactory->CreateSphereModelData();
	sphere_ = assetFactory->CreateModelInstance(sphereModelData_);
	sphere_->SetTextureHandle(sphereTex_.gpuHandle);
	sphere_->GetMaterial().SetEnableLighting(true);

	// === ライト ===
	light_ = std::make_unique<Light>();
}

void DemoScene::Update() {
	Framework* framework = GetFramework();

#ifdef USE_IMGUI
	ImGui::Begin("Debug");

	ImGui::Text("%f", ImGui::GetIO().Framerate);

	// シーンの作り直し
	if (ImGui::Button("Open Game Scene")) {
		ChangeScene("Game");
	}
	if (ImGui::Button("Reload Scene")) {
		ChangeScene("Demo");
	}

	framework->GetCameraManager()->DrawImGui();
	ImGui::Separator();

	ImGui::Combo("Blend Mode", &currentBlendMode_, kBlendModeNames, static_cast<int>(BlendMode::kCountOfBlendMode));

	//球
	ImGui::DragFloat3("Sphere Translate", &sphere_->GetTranslate().x, 0.1f);
	ImGui::DragFloat3("Sphere Rotate", &sphere_->GetRotate().x, 0.01f);
	ImGui::DragFloat3("Sphere Scale", &sphere_->GetScale().x, 0.01f);
	ImGui::ColorEdit4("Sphere Color", &sphere_->GetColor().x);
	ImGui::DragFloat("Shininess", &sphere_->GetMaterial().GetShininess(), 0.5f, 1.0f, 1000.0f);

	//ライト
	ImGui::ColorEdit4("Light Color", &light_->GetDirectionalLight()->color.x);
	ImGui::DragFloat3("Light Direction", &light_->GetDirectionalLight()->direction.x, 0.1f);
	ImGui::DragFloat("Light Intensity", &light_->GetDirectionalLight()->intensity, 0.1f);

	//スプライト（Setterで書き戻すので、値をコピーしてから編集する）
	if (ImGui::TreeNode("Sprite")) {
		bool visible = sprite_->IsVisible();
		Vector2 position = sprite_->GetPosition();
		float rotation = sprite_->GetRotation();
		Vector2 size = sprite_->GetSize();
		Vector2 anchorPoint = sprite_->GetAnchorPoint();
		Vector4 color = sprite_->GetColor();
		bool flipX = sprite_->IsFlipX();
		bool flipY = sprite_->IsFlipY();
		Vector2 textureLeftTop = sprite_->GetTextureLeftTop();
		Vector2 textureSize = sprite_->GetTextureSize();

		ImGui::Checkbox("Visible", &visible);
		ImGui::DragFloat2("Position", &position.x, 1.0f);
		ImGui::SliderAngle("Rotation", &rotation);
		ImGui::DragFloat2("Size", &size.x, 1.0f);
		ImGui::SliderFloat2("Anchor Point", &anchorPoint.x, 0.0f, 1.0f);
		ImGui::ColorEdit4("Color", &color.x);
		ImGui::Checkbox("Flip X", &flipX);
		ImGui::SameLine();
		ImGui::Checkbox("Flip Y", &flipY);
		ImGui::DragFloat2("Texture Left Top", &textureLeftTop.x, 1.0f);
		ImGui::DragFloat2("Texture Size", &textureSize.x, 1.0f);
		if (ImGui::Button("Adjust Texture Size")) {
			sprite_->AdjustTextureSize();
		} else {
			sprite_->SetSize(size);
			sprite_->SetTextureRect(textureLeftTop, textureSize);
		}
		ImGui::DragFloat2("UV Translate", &uvTransformSprite_.translate.x, 0.01f);
		ImGui::DragFloat2("UV Scale", &uvTransformSprite_.scale.x, 0.01f);
		ImGui::SliderAngle("UV Rotate", &uvTransformSprite_.rotate.z);

		sprite_->SetVisible(visible);
		sprite_->SetPosition(position);
		sprite_->SetRotation(rotation);
		sprite_->SetAnchorPoint(anchorPoint);
		sprite_->SetColor(color);
		sprite_->SetFlipX(flipX);
		sprite_->SetFlipY(flipY);
		ImGui::TreePop();
	}

	ImGui::End();
#endif

	// スプライトUV更新
	Matrix4x4 uvTransformMatrix = MakeScaleMatrix(uvTransformSprite_.scale);
	uvTransformMatrix = Multiply(uvTransformMatrix, MakeRotateZMatrix(uvTransformSprite_.rotate.z));
	uvTransformMatrix = Multiply(uvTransformMatrix, MakeTranslateMatrix(uvTransformSprite_.translate));
	sprite_->SetUVTransform(uvTransformMatrix);

	// 追従カメラの更新（追従対象の更新後、VPを使う処理の前に行う）
	CameraManager* cameraMgr = framework->GetCameraManager();
	cameraMgr->GetController()->Update(framework->GetDeltaTime());
}

void DemoScene::Draw(ID3D12GraphicsCommandList* commandList) {
	Framework* framework = GetFramework();
	PipelineStateManager* psoMgr = framework->GetPipelineStateManager();
	CameraManager* cameraMgr = framework->GetCameraManager();
	ConstantBufferAllocator& constantBuffers = *framework->GetDirectX()->GetFrameContext()->constantBuffers;
	BlendMode blendMode = static_cast<BlendMode>(currentBlendMode_);

	// 3D描画（球）: ライト(b1)とカメラ(b2)をセットしてから描く
	psoMgr->SetPipeline(commandList, PipelineStateManager::kObject3D, BlendMode::kNone);
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kDirectionalLight), light_->GetDirectionalLightAddress(constantBuffers));
	commandList->SetGraphicsRootConstantBufferView(
		static_cast<UINT>(PipelineStateManager::RootParameter::kCamera), cameraMgr->GetActiveCamera()->GetCameraAddress(constantBuffers));
	sphere_->Draw(cameraMgr->GetViewProjection());

	// 2D描画
	framework->GetSpriteCommon()->PreDraw(blendMode);
	sprite_->Draw();
}

void DemoScene::Finalize() {
	// コントローラがこのシーンのメンバを指したまま残らないようにする
	CameraController* controller = GetFramework()->GetCameraManager()->GetController();
	controller->SetTarget(nullptr);
	controller->SetEnabled(false);

	light_.reset();
	sphere_.reset();
	sphereModelData_.reset();   // 球メッシュの頂点・インデックスリソース
	sprite_.reset();            // 四角形メッシュは共有、定数バッファはアロケータなので専用のGPUリソースなし
	GetFramework()->GetAudio()->Stop(voice1_);
	voice1_ = Engine::kInvalidVoiceId;
	soundData1_.reset();
	tex_ = {};                  // ID3D12Resource (texture) と SRV スロット
	sphereTex_ = {};
}
