#include "DemoScene.h"
#include "SceneNames.h"
#include <cmath>

#include "Core/Framework.h"
#include "Audio/SoundLoader.h"
#include "3D/CameraManager.h"
#include "3D/ParticleManager.h"
#include "3D/ParticleTemplates.h"
#include "DebugTools/DebugDraw.h"
#include "Input/Input.h"
#include "Math/TransformMatrix.h"
#include "Asset/ModelManager.h"

#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

using namespace Engine;

void DemoScene::Initialize() {
	Framework* framework = GetFramework();
	AssetFactory* assetFactory = framework->GetAssetFactory();

	// === テクスチャ ===
	tex_ = assetFactory->LoadTexture("Resource/uvChecker.png");
	sphereTex_ = assetFactory->LoadTexture("Resource/monsterBall.png");

	// === 音声 ===
	soundData1_ = framework->GetSoundLoader()->Load("Resource/Alarm01.wav");
	voice1_ = framework->GetAudio()->Play(soundData1_);

	// === スプライト ===
	sprite_ = assetFactory->CreateSprite(tex_); // テクスチャと同じ大きさで作られる
	sprite_->SetSize(Vector2{ 640.0f, 360.0f });
	sprite_->SetVisible(false);                // 球の確認の邪魔にならないよう、ImGuiで表示を切り替える

	// === 球（鏡面反射の確認用） ===
	sphereModel_ = framework->GetModelManager()->GetPrimitive(PrimitiveType::kSphere);
	sphere_ = assetFactory->CreateObject3d(sphereModel_);
	sphere_->SetTextureHandle(sphereTex_.gpuHandle);
	sphere_->GetMaterial().SetEnableLighting(true);
	// ライトは Object3dCommon が持つ（シーン切り替えで初期値に戻る）

	// === パーティクル（使用例） ===
	// グループを作り、そのグループの「出し方の初期値」を決めておく。エミッタは、その出し方で一定間隔ごとに出す
	ParticleManager* particleMgr = framework->GetParticleManager();
	particleMgr->CreateParticleGroup(kFireGroup, "Resource/circle.png", 256, BlendMode::kAdd);
	EmitSettings& fire = particleMgr->GetEmitSettings(kFireGroup);
	fire.direction = Vector3{ 0.0f, 1.0f, 0.0f }; // 上へ
	fire.spreadAngle = 0.4f;
	fire.speedMin = 0.8f;
	fire.speedMax = 1.6f;
	fire.lifetimeMin = 0.6f;
	fire.lifetimeMax = 1.2f;
	fire.sizeMin = 0.3f;
	fire.sizeMax = 0.5f;
	fire.endSizeRatio = 0.2f;
	fire.startColor = Vector4{ 1.0f, 0.6f, 0.1f, 1.0f };
	fire.endColor = Vector4{ 1.0f, 0.1f, 0.0f, 0.0f };
	fire.positionJitter = Vector3{ 0.2f, 0.0f, 0.2f };

	fireEmitter_.Initialize(particleMgr, kFireGroup);
	fireEmitter_.SetPosition(Vector3{ 0.0f, 1.2f, 0.0f });
	fireEmitter_.SetCount(4);
	fireEmitter_.SetFrequency(0.05f);

	// 同じグループに、違う出し方のエミッタを置く（エミッタだけの出し方）
	EmitSettings spark = fire;
	spark.spreadAngle = 3.14159265f; // 全方向
	spark.speedMin = 2.0f;
	spark.speedMax = 4.0f;
	spark.lifetimeMin = 0.3f;
	spark.lifetimeMax = 0.6f;
	spark.sizeMin = 0.08f;
	spark.sizeMax = 0.12f;
	spark.acceleration = Vector3{ 0.0f, -4.0f, 0.0f }; // 落ちる
	spark.startColor = Vector4{ 1.0f, 0.9f, 0.5f, 1.0f };
	sparkEmitter_.Initialize(particleMgr, kFireGroup);
	sparkEmitter_.SetEmitSettings(spark);
	sparkEmitter_.SetPosition(Vector3{ 0.0f, 1.2f, 0.0f });
	sparkEmitter_.SetCount(6);
	sparkEmitter_.SetFrequency(0.4f);

	// 場（風）: 球の上の範囲にいる粒を、+X へ流す。炎のグループだけに効かせる
	AccelerationField wind;
	wind.acceleration = Vector3{ 3.0f, 0.0f, 0.0f };
	wind.area = AABB{ Vector3{ -2.0f, 1.8f, -2.0f }, Vector3{ 2.0f, 4.0f, 2.0f } };
	particleMgr->AddField(kWindField, wind);
	particleMgr->SetFieldTargetGroups(kWindField, { kFireGroup });

	// === パーティクルのテンプレート（使用例） ===
	// 標準テンプレートから、そのままグループを作る（見た目・出し方の初期値が入る）
	const ParticleTemplate templates[kTemplateCount] = {
		ParticleTemplates::Fire(), ParticleTemplates::Spark(), ParticleTemplates::Smoke(),
		ParticleTemplates::Explosion(), ParticleTemplates::Sparkle(), ParticleTemplates::Debris(),
	};
	for (int i = 0; i < kTemplateCount; ++i) {
		particleMgr->CreateParticleGroup(kTemplateGroups[i], templates[i]);
	}

	// テンプレートをコピーして、動きを1から作る: 回りながら上がる光（更新処理で、速度を毎フレーム少し回す）
	ParticleTemplate spiral = ParticleTemplates::Sparkle();
	spiral.emit.direction = Vector3{ 1.0f, 0.0f, 0.0f };
	spiral.emit.spreadAngle = 0.1f;
	spiral.emit.speedMin = 2.5f;
	spiral.emit.speedMax = 3.0f;
	spiral.emit.positionJitter = Vector3{ 0.0f, 0.0f, 0.0f };
	spiral.emit.acceleration = Vector3{ 0.0f, 1.0f, 0.0f };
	spiral.emit.drag = 0.0f;
	spiral.emit.lifetimeMin = 2.0f;
	spiral.emit.lifetimeMax = 2.5f;
	spiral.emit.endColor = Vector4{ 1.0f, 0.4f, 0.9f, 0.0f };
	spiral.updater = [](Particle& particle, float dt) {
		// 水平の速度を、Y軸の周りに回す（円を描く）
		const float angle = 4.0f * dt;
		const float c = std::cos(angle);
		const float s = std::sin(angle);
		const Vector3 v = particle.velocity;
		particle.velocity.x = v.x * c - v.z * s;
		particle.velocity.z = v.x * s + v.z * c;
		// 大きさを、脈打つように変える（標準の動きが決めた大きさを、上書きする）
		particle.size *= 1.0f + 0.3f * std::sin(particle.age * 20.0f);
	};
	particleMgr->CreateParticleGroup(kSpiralGroup, spiral);
	spiralEmitter_.Initialize(particleMgr, kSpiralGroup);
	spiralEmitter_.SetPosition(Vector3{ 3.0f, -1.0f, 0.0f });
	spiralEmitter_.SetCount(1);
	spiralEmitter_.SetFrequency(0.03f);

	// === エディタのアウトライナに登録する（値をコードで決め終えた後。保存した上書きがあれば、ここで戻る） ===
	AddToEditor("Sphere", sphere_.get(), "Objects");
	AddToEditor("Sprite", sprite_.get(), "Sprites");
	AddToEditor("FireEmitter", &fireEmitter_, "Particles");
	AddToEditor("SparkEmitter", &sparkEmitter_, "Particles");
	AddToEditor("SpiralEmitter", &spiralEmitter_, "Particles");
	AddToEditor("DirectionalLight", &framework->GetObject3dCommon()->GetLight(), "Light");
}

void DemoScene::Update() {
	// スプライトUV更新
	Matrix4x4 uvTransformMatrix = MakeScaleMatrix(uvTransformSprite_.scale);
	uvTransformMatrix = Multiply(uvTransformMatrix, MakeRotateZMatrix(uvTransformSprite_.rotate.z));
	uvTransformMatrix = Multiply(uvTransformMatrix, MakeTranslateMatrix(uvTransformSprite_.translate));
	sprite_->SetUVTransform(uvTransformMatrix);

	// パーティクル（エミッタで出してから、マネージャで進める）
	const float deltaTime = GetFramework()->GetDeltaTime();
	fireEmitter_.Update(deltaTime);
	sparkEmitter_.Update(deltaTime);
	spiralEmitter_.Update(deltaTime);

	// 選んだテンプレートを、一定間隔で出す（個数も、テンプレートの出し方の初期値のまま）
	if (autoEmitTemplate_) {
		templateTimer_ += deltaTime;
		const char* group = kTemplateGroups[selectedTemplate_];
		while (templateInterval_ > 0.0f && templateTimer_ >= templateInterval_) {
			GetFramework()->GetParticleManager()->Emit(group, templatePosition_, GetFramework()->GetParticleManager()->GetEmitSettings(group));
			templateTimer_ -= templateInterval_; // 超えた分は持ち越す
		}
	}

	// 場の範囲を、線で表示する（有効なときだけ）
	ParticleManager* particleMgr = GetFramework()->GetParticleManager();
	if (particleMgr->IsFieldEnabled(kWindField)) {
		GetFramework()->GetDebugDraw()->Draw(particleMgr->GetField(kWindField).area, Vector4{ 0.3f, 0.8f, 1.0f, 1.0f });
	}
	particleMgr->Update(deltaTime);

	// エディタで置いた目印（DemoBeacon）を、デバッグ線の球で出す（置いた物は、使うときに取り出す）
	beaconTime_ += deltaTime;
	for (DemoBeacon* beacon : GetPlacedObjects<DemoBeacon>()) {
		const float scale = beacon->pulse_ ? 1.0f + 0.15f * std::sin(beaconTime_ * 4.0f) : 1.0f;
		GetFramework()->GetDebugDraw()->Sphere(beacon->GetPosition(), beacon->radius_ * scale, beacon->color_);
	}
}

void DemoScene::DrawImGui() {
#ifdef USE_IMGUI
	Framework* framework = GetFramework();
	ImGui::Begin("Debug");

	ImGui::Text("%f", ImGui::GetIO().Framerate);

	// シーンの作り直し
	if (ImGui::Button("Open Game Scene")) {
		ChangeScene(SceneNames::kGame);
	}
	if (ImGui::Button("Reload Scene")) {
		ChangeScene(SceneNames::kDemo);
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

	//ライト（全3Dオブジェクトで共有。Object3dCommon が持つ）
	Light::DirectionalLight* directionalLight = framework->GetObject3dCommon()->GetLight().GetDirectionalLight();
	ImGui::ColorEdit4("Light Color", &directionalLight->color.x);
	ImGui::DragFloat3("Light Direction", &directionalLight->direction.x, 0.1f);
	ImGui::DragFloat("Light Intensity", &directionalLight->intensity, 0.1f);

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

	// パーティクルのテンプレート
	if (ImGui::TreeNode("Particle Template")) {
		ParticleManager* particleMgr = framework->GetParticleManager();
		if (ImGui::Combo("Template", &selectedTemplate_, kTemplateNames, kTemplateCount)) {
			templateInterval_ = kTemplateIntervals[selectedTemplate_]; // テンプレートに合った間隔にする
			templateTimer_ = 0.0f;
		}
		ImGui::Checkbox("Auto Emit", &autoEmitTemplate_);
		ImGui::DragFloat("Interval", &templateInterval_, 0.01f, 1.0f / 60.0f, 5.0f);
		ImGui::DragFloat3("Position", &templatePosition_.x, 0.1f);
		if (ImGui::Button("Emit")) {
			const char* group = kTemplateGroups[selectedTemplate_];
			particleMgr->Emit(group, templatePosition_, particleMgr->GetEmitSettings(group));
		}
		// 破片の形を差し替える（基本図形・obj）
		static constexpr const char* kDebrisShapes[] = { "Box", "Sphere", "axis.obj" };
		if (ImGui::Combo("Debris Shape", &debrisShape_, kDebrisShapes, 3)) {
			const char* debris = kTemplateGroups[kDebrisIndex];
			switch (debrisShape_) {
			case 0: particleMgr->SetParticleGroupPrimitive(debris, PrimitiveType::kBox); break;
			case 1: particleMgr->SetParticleGroupPrimitive(debris, PrimitiveType::kSphere); break;
			default: particleMgr->SetParticleGroupModel(debris, "Resource/Model/axis.obj"); break;
			}
		}
		ImGui::Text("Particles: %zu", particleMgr->GetParticleCount(kTemplateGroups[selectedTemplate_]));
		ImGui::TreePop();
	}

	// パーティクルの場（風）
	if (ImGui::TreeNode("Particle Field")) {
		ParticleManager* particleMgr = framework->GetParticleManager();
		bool windEnabled = particleMgr->IsFieldEnabled(kWindField);
		if (ImGui::Checkbox("Wind Enabled", &windEnabled)) {
			particleMgr->SetFieldEnabled(kWindField, windEnabled);
		}
		AccelerationField& wind = particleMgr->GetField(kWindField);
		ImGui::DragFloat3("Acceleration", &wind.acceleration.x, 0.1f);
		ImGui::DragFloat3("Area Min", &wind.area.min.x, 0.1f);
		ImGui::DragFloat3("Area Max", &wind.area.max.x, 0.1f);
		ImGui::Text("Particles: %zu", particleMgr->GetParticleCount(kFireGroup));
		ImGui::TreePop();
	}

	ImGui::End();
#endif
}

void DemoScene::Draw(ID3D12GraphicsCommandList* commandList) {
	(void)commandList; // 3D・2DともObject3dCommon / SpriteCommonが今フレームのコマンドリストを使う
	Framework* framework = GetFramework();
	BlendMode blendMode = static_cast<BlendMode>(currentBlendMode_);

	// 3D描画（球）: パイプライン・ライト(b1)・カメラ(b2)は Object3dCommon がセットする
	framework->GetObject3dCommon()->PreDraw(BlendMode::kNone);
	sphere_->Draw();
	DrawPlacedObjects(); // エディタで置いた物（コンテンツブラウザからビューポートへ、モデルをドラッグして置く）

	// パーティクル（不透明なモデルの後、スプライトの前）
	framework->GetParticleManager()->Draw();

	// 2D描画
	framework->GetSpriteCommon()->PreDraw(blendMode);
	sprite_->Draw();
}

void DemoScene::Finalize() {
	ParticleManager* particleMgr = GetFramework()->GetParticleManager();
	particleMgr->RemoveField(kWindField);
	particleMgr->RemoveParticleGroup(kFireGroup);
	for (const char* group : kTemplateGroups) {
		particleMgr->RemoveParticleGroup(group);
	}
	particleMgr->RemoveParticleGroup(kSpiralGroup);
	sphere_.reset();
	sphereModel_.reset();   // 参照を手放す（球のモデル自体は ModelManager が持ち続け、ほかのシーンでも使い回す）
	sprite_.reset();            // 四角形メッシュは共有、定数バッファはアロケータなので専用のGPUリソースなし
	GetFramework()->GetAudio()->Stop(voice1_);
	voice1_ = Engine::kInvalidVoiceId;
	soundData1_.reset();
	tex_ = {};                  // ID3D12Resource (texture) と SRV スロット
	sphereTex_ = {};
}
