#include "PlacedModel.h"

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <vector>

#include "3D/Model.h"
#include "Animation/Animator.h"
#include "Asset/AssetFactory.h"
#include "Core/Framework.h"
#include "Editor/EditorManager.h"
#include "DebugTools/DebugDraw.h"
#include "Math/TransformMatrix.h"
#include "Animation/SkeletonShape.h"
#include "Animation/SpringBone.h"
#include "Core/DebugUtil.h"
#include "Input/Input.h"
#include "Asset/ModelManager.h"
#include "Graphics/PrimitiveMesh.h"
#include "Animation/ExpressionTimeline.h"

namespace Engine {

PlacedModel::PlacedModel() = default;
PlacedModel::~PlacedModel() = default;

void PlacedModel::OnCreated() {
	ApplyAssets();
}

void PlacedModel::SetModelPath(const std::string& path) {
	modelPath_ = path;
	ApplyAssets();
}

void PlacedModel::OnProperties(InspectorFields& fields) {
	fields.Model("Model", modelPath_);
	fields.Texture("Texture", texturePath_);
	fields.Color("Color", color_);
	fields.Bool("Enable Lighting", lighting_);
	fields.Float("Shininess", shininess_, 0.5f, 1.0f, 1000.0f);
	// トゥーン（VRM の MToon の部分だけに効く）
	fields.Float("Toon Shade Shift", toonShadeShift_, 0.01f, -1.0f, 1.0f);
	fields.Color("Toon Shade Color", toonShadeColor_);

	// 輪郭線と、足元の影
	fields.Separator("輪郭線と影");
	static constexpr const char* kOutlineModes[] = { "自動", "ファイルの設定", "すべてに付ける", "なし" };
	fields.Enum("Outline", outlineMode_, kOutlineModes, 4);
	if (!fields.IsDrawing() || outlineMode_ == 2 || outlineMode_ == 0) {
		fields.Float("Outline Width", outlineWidth_, 0.0001f, 0.0f, 0.05f, "%.4f");
	}
	if (!fields.IsDrawing() || outlineMode_ <= 1) {
		fields.Float("Outline Width Scale", outlineWidthScale_, 0.01f, 0.0f, 10.0f);
	}
	if (!fields.IsDrawing() || outlineMode_ != 3) {
		fields.Color("Outline Color", outlineColor_);
	}
	fields.Bool("Shadow", shadow_);
	if (!fields.IsDrawing() || shadow_) {
		fields.Float("Shadow Opacity", shadowOpacity_, 0.01f, 0.0f, 1.0f);
		fields.Float("Shadow Height", shadowHeight_, 0.01f, -10.0f, 10.0f);
	}

	// 骨のアニメーション（骨のあるモデルのときだけ表示する。保存は、ファイルのパスと名前で）
	const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr;
	const bool hasSkeleton = model != nullptr && model->HasSkeleton();
	if (fields.IsDrawing() && !hasSkeleton) {
		return;
	}
	fields.Separator("アニメーション");
	// 切り替えの設定（.controller.json）。設定すると、下のファイル・名前・ループ・速さの代わりに、状態で切り替える
	fields.Asset("Animation Controller", controllerPath_, AssetKind::kAnimationController);
	if (fields.IsDrawing() && !controllerPath_.empty()) {
		if (fields.Button("切り替えを編集##EditController")) {
			Framework* framework = GetContext().framework;
			if (framework != nullptr && framework->GetEditor() != nullptr) {
				framework->GetEditor()->OpenAnimationController(controllerPath_, GetName());
			}
		}
		if (!controllerError_.empty()) {
			fields.Text(("設定にまちがいがあるので、使っていません: " + controllerError_).c_str());
		}
	}
	if (fields.IsDrawing() && controller_ != nullptr) {
		DrawControllerFields(fields);
	}
	// 1つのアニメーションを流す設定（切り替えの設定を使っているときは、表示しない）
	const bool singleClip = !fields.IsDrawing() || controller_ == nullptr;
	if (singleClip) {
		// アニメーションのファイル（.vrma。空なら、モデルのファイルに入っているアニメーション）
		fields.Asset("Animation File", animationFile_, AssetKind::kAnimation);
		if (fields.IsDrawing()) {
			// 名前は、使えるアニメーションから選ぶ
			std::vector<const char*> labels = { "（なし）" };
			int index = 0;
			if (const std::vector<std::shared_ptr<const AnimationClip>>* clips = AvailableClips()) {
				for (const std::shared_ptr<const AnimationClip>& clip : *clips) {
					if (clip->name == animationName_) {
						index = static_cast<int>(labels.size());
					}
					labels.push_back(clip->name.c_str());
				}
			}
			fields.Enum("Animation", index, labels.data(), static_cast<int>(labels.size()));
			animationName_ = index > 0 ? labels[static_cast<size_t>(index)] : "";
		} else {
			fields.String("Animation", animationName_);
		}
		fields.Bool("Loop", loopAnimation_);
		fields.Float("Animation Speed", animationSpeed_, 0.01f, -4.0f, 4.0f);
	}
	fields.Bool("Play Animation", playAnimation_);
	// ループのつなぎ目（最後と最初の姿勢が違うアニメーションを、なめらかにつなぐ時間。0 で混ぜない）
	fields.Float("Loop Blend", loopBlend_, 0.01f, 0.0f, 2.0f);
	fields.Bool("Show Bones", showBones_);
	fields.Bool("Bones In Front", bonesInFront_);
	if (fields.IsDrawing() && controller_ == nullptr && object_->GetAnimator() != nullptr && object_->GetAnimator()->GetClip() != nullptr) {
		const Animator* animator = object_->GetAnimator();
		char text[96];
		std::snprintf(text, sizeof(text), "再生位置 %.2f / %.2f 秒", animator->GetTime(), animator->GetDuration());
		fields.Text(text);
	}

	// 表情（VRM の表情。0〜1）
	fields.Separator("表情");
	const bool hasExpressions = object_ != nullptr && object_->HasExpressions();
	if (fields.IsDrawing() && !hasExpressions) {
		fields.Text("このモデルには、表情がありません（VRM の表情の設定）");
	} else {
		if (fields.IsDrawing() && !modelPath_.empty() && HasSkeleton()) {
			// アニメーションの決まった時間に、表情を変える（モデルのファイルごと）
			if (fields.Button("表情のタイムライン（アニメーションごと）##EditExpressionTimeline")) {
				Framework* framework = GetContext().framework;
				if (framework != nullptr && framework->GetEditor() != nullptr) {
					framework->GetEditor()->OpenExpressionTimeline(modelPath_, GetName());
				}
			}
			fields.Text("タイムラインにキーがある表情は、アニメーションの間、下の値の代わりに使う");
		}
		fields.Bool("Auto Blink", autoBlink_);
		for (size_t i = 0; i < kExpressionCount; ++i) {
			const char* name = kExpressionNames[i];
			if (fields.IsDrawing() && object_->GetModel()->FindExpression(name) < 0) {
				continue; // このモデルにない表情は、出さない（保存はする）
			}
			const std::string label = std::string("Face ") + name;
			fields.Float(label.c_str(), expressions_[i], 0.01f, 0.0f, 1.0f);
		}
	}

	// 揺れもの（髪・スカート・胸など。VRM のスプリングボーン。値は、VRM で決めたものに掛ける倍率）
	fields.Separator("揺れもの");
	if (fields.IsDrawing() && object_ != nullptr && object_->GetSpringBones() != nullptr && !modelPath_.empty()) {
		// 髪・胸・服ごとの値は、モデルのファイルごと（どこに置いても同じ）。ここの値は、置いた物ごとに、さらに掛ける倍率
		if (fields.Button("髪・胸・服ごとの設定（モデルごと）##EditSpringProfile")) {
			Framework* framework = GetContext().framework;
			if (framework != nullptr && framework->GetEditor() != nullptr) {
				framework->GetEditor()->OpenSpringBoneEditor(modelPath_);
			}
		}
		fields.Text("下の値は、この置いた物だけに、さらに掛ける倍率");
	}
	fields.Bool("Spring Bones", springEnabled_);
	fields.Float("Spring Stiffness", springStiffness_, 0.01f, 0.0f, 4.0f);
	fields.Float("Spring Gravity", springGravity_, 0.01f, -4.0f, 4.0f);
	fields.Float("Spring Drag", springDrag_, 0.01f, 0.0f, 4.0f);
	fields.Bool("Show Colliders", showColliders_);
	if (fields.IsDrawing()) {
		SpringBoneSystem* springs = object_ != nullptr ? object_->GetSpringBones() : nullptr;
		if (springs == nullptr) {
			fields.Text("このモデルには、揺れものがありません（VRM の髪・服などの揺れの設定）");
		} else {
			char text[96];
			std::snprintf(text, sizeof(text), "揺れる骨 %zu 本・当たり判定 %zu 個", springs->GetJointCount(), springs->GetColliderCount());
			fields.Text(text);
			if (fields.Button("揺れを戻す##ResetSprings")) {
				springs->Reset();
			}
		}
	}
}

void PlacedModel::SetExpression(const std::string& name, float weight) {
	for (size_t i = 0; i < kExpressionCount; ++i) {
		if (name == kExpressionNames[i]) {
			expressions_[i] = std::clamp(weight, 0.0f, 1.0f);
		}
	}
}

float PlacedModel::GetExpression(const std::string& name) const {
	for (size_t i = 0; i < kExpressionCount; ++i) {
		if (name == kExpressionNames[i]) {
			return expressions_[i];
		}
	}
	return 0.0f;
}

void PlacedModel::RememberClipKey(const std::string& file, const std::shared_ptr<const AnimationClip>& clip) const {
	if (clip == nullptr) {
		return;
	}
	ClipKey& entry = clipKeys_[clip.get()];
	if (entry.clip.lock() != clip) {
		entry.clip = clip;
		entry.key = ExpressionAnimationKey(file, clip->name);
	}
}

const std::string* PlacedModel::FindClipKey(const AnimationClip* clip) const {
	if (clip == nullptr) {
		return nullptr;
	}
	const auto found = clipKeys_.find(clip);
	if (found == clipKeys_.end() || found->second.clip.lock().get() != clip) {
		return nullptr; // 覚えていない（消えたアニメーションの場所に、別のものができた場合も）
	}
	return &found->second.key;
}

std::string PlacedModel::GetAnimationKey(const std::string& file, const std::string& clip) const {
	const std::shared_ptr<const AnimationClip> found = ResolveClip(file, clip);
	return found != nullptr ? ExpressionAnimationKey(file, found->name) : std::string();
}

std::vector<std::string> PlacedModel::GetModelExpressionNames() const {
	std::vector<std::string> names;
	if (const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr) {
		for (const Model::Expression& expression : model->GetExpressions()) {
			names.push_back(expression.name);
		}
	}
	return names;
}

void PlacedModel::ApplyExpressions(float deltaTime, bool allowAutoBlink) {
	if (object_ == nullptr || !object_->HasExpressions()) {
		return;
	}
	// 表情のタイムライン: 今のアニメーション（と、切り替えの途中なら前のもの）に付けた表情
	const ExpressionClip* current = nullptr;
	const ExpressionClip* previous = nullptr;
	const Animator* animator = object_->GetAnimator();
	if (animator != nullptr && !modelPath_.empty()) {
		const ExpressionTimeline& timeline = GetExpressionTimeline(modelPath_);
		if (!timeline.animations.empty()) {
			if (const std::string* key = FindClipKey(animator->GetClip().get())) {
				current = timeline.Find(*key);
			}
			if (const std::string* key = FindClipKey(animator->GetPreviousClip())) {
				previous = timeline.Find(*key);
			}
		}
	}
	// タイムラインでまばたきを動かしている間は、自動のまばたきを止める
	if ((current != nullptr && current->DrivesBlink()) || (previous != nullptr && previous->DrivesBlink())) {
		allowAutoBlink = false;
	}
	// まばたき: 2〜6 秒ごとに、0.15 秒で閉じて開く
	constexpr float kBlinkDuration = 0.15f;
	float blink = 0.0f;
	if (autoBlink_ && allowAutoBlink) {
		if (blinkTime_ >= 0.0f) {
			blinkTime_ += deltaTime;
			const float t = blinkTime_ / kBlinkDuration;
			blink = t < 0.5f ? t * 2.0f : (std::max)(0.0f, 2.0f - t * 2.0f);
			if (blinkTime_ >= kBlinkDuration) {
				blinkTime_ = -1.0f;
			}
		} else {
			blinkTimer_ -= deltaTime;
			if (blinkTimer_ <= 0.0f) {
				blinkSeed_ = blinkSeed_ * 1664525u + 1013904223u;
				blinkTimer_ = 2.0f + static_cast<float>((blinkSeed_ >> 8) % 4000u) / 1000.0f;
				blinkTime_ = 0.0f;
			}
		}
	}
	object_->ResetExpressions(); // タイムラインだけで使う表情（blinkLeft など）も、使わなくなったら 0 に戻す
	for (size_t i = 0; i < kExpressionCount; ++i) {
		float weight = expressions_[i];
		if (std::string_view(kExpressionNames[i]) == "blink") {
			weight = (std::max)(weight, blink);
		}
		object_->SetExpression(kExpressionNames[i], weight);
	}
	if (current == nullptr && previous == nullptr) {
		return;
	}
	// キーがある表情だけ、タイムラインの強さにする（キーのない側は、詳細パネルの値と混ぜる）
	EvaluateExpressionTimeline(current, animator->GetClipTime(), previous, animator->GetPreviousClipTime(), animator->GetFadeWeight(),
		[this](const std::string& name) { return GetExpression(name); }, timelineValues_);
	for (const auto& [name, weight] : timelineValues_) {
		object_->SetExpression(name, weight);
	}
}

void PlacedModel::ApplySpringSettings() {
	if (SpringBoneSystem* springs = object_ != nullptr ? object_->GetSpringBones() : nullptr) {
		SpringBoneSettings& settings = springs->GetSettings();
		settings.enabled = springEnabled_;
		settings.stiffnessScale = springStiffness_;
		settings.gravityScale = springGravity_;
		settings.dragScale = springDrag_;
		// モデルのファイルごとの設定（髪・胸・服。Sora.vrm なら Sora.spring.json。エディタで編集中なら、その内容）
		if (!modelPath_.empty()) {
			springs->SetProfile(GetSpringBoneProfile(modelPath_));
		}
	}
}

void PlacedModel::DrawColliders() const {
	const SpringBoneSystem* springs = object_ != nullptr ? object_->GetSpringBones() : nullptr;
	const Animator* animator = object_ != nullptr ? object_->GetAnimator() : nullptr;
	Framework* framework = GetContext().framework;
	if (springs == nullptr || animator == nullptr || framework == nullptr) {
		return;
	}
	DebugDraw* debugDraw = framework->GetDebugDraw();
	const WorldTransform& transform = GetTransform();
	const Matrix4x4 objectWorld = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	std::vector<SpringBoneSystem::ColliderShape> shapes;
	springs->GetColliderShapes(*animator, objectWorld, shapes);

	constexpr Vector4 kColliderColor = { 0.35f, 0.8f, 1.0f, 1.0f };
	const bool depthTest = debugDraw->IsDepthTest();
	debugDraw->SetDepthTest(!bonesInFront_);
	for (const SpringBoneSystem::ColliderShape& shape : shapes) {
		debugDraw->Sphere(shape.start, shape.radius, kColliderColor, 12);
		const Vector3 axis = shape.end - shape.start;
		if (LengthSquared(axis) > 1e-10f) {
			// カプセル: 両端の球と、つなぐ 4 本の線
			debugDraw->Sphere(shape.end, shape.radius, kColliderColor, 12);
			const Vector3 direction = Normalize(axis);
			const Vector3 side = Normalize(Perpendicular(direction)) * shape.radius;
			const Vector3 up = Normalize(Cross(direction, side)) * shape.radius;
			for (const Vector3& offset : { side, side * -1.0f, up, up * -1.0f }) {
				debugDraw->Line(shape.start + offset, shape.end + offset, kColliderColor);
			}
		}
	}
	debugDraw->SetDepthTest(depthTest);
}

void PlacedModel::OnPropertiesChanged() {
	ApplyAssets();
	ApplyAnimation();
	ApplyExpressions(0.0f, false); // 詳細パネルの表情の強さを、一時停止・停止中にも見えるように
}

void PlacedModel::Update(float deltaTime) {
	if (object_ == nullptr) {
		return;
	}
	if (UpdatePreview()) {
		if (showBones_) {
			DrawBones();
		}
		if (showColliders_) {
			DrawColliders();
		}
		ApplyExpressions(deltaTime, false); // 確かめている時間の表情（自動のまばたきは止める）
		return; // エディタで確かめている姿勢のまま
	}
	Sync(); // 揺れものは、モデルの今の位置・向きで計算する
	ApplySpringSettings();
	if (Animator* animator = object_->GetAnimator()) {
		animator->SetLoopBlendTime(loopBlend_);
	}
	ApplyAnimation();
	if (controller_ != nullptr) {
		// キーで、トリガーを引く（コントローラーの "keys"。エディタの入力中は、キーボードが止まっている）
		Framework* framework = GetContext().framework;
		if (framework != nullptr && framework->GetInput() != nullptr) {
			const Keyboard& keyboard = framework->GetInput()->GetKeyboard();
			const AnimationControllerDefinition& definition = controller_->GetDefinition();
			for (const AnimationKeyBinding& binding : definition.keys) {
				const BYTE code = Keyboard::KeyCodeFromName(binding.key);
				const AnimationParameter* parameter = definition.FindParameter(binding.trigger);
				if (code != 0 && parameter != nullptr && parameter->type == AnimationParameterType::kTrigger && keyboard.TriggerKey(code)) {
					controller_->SetTrigger(binding.trigger);
				}
			}
			// オン・オフ・数の値: 押している間だけ変える（数は、なめらかに近づける。離すと、最初の値に戻る）
			for (const AnimationParameter& parameter : definition.parameters) {
				if (parameter.type == AnimationParameterType::kTrigger) {
					continue;
				}
				bool bound = false;
				bool held = false;
				float target = parameter.value;
				for (const AnimationKeyBinding& binding : definition.keys) {
					if (binding.trigger != parameter.name) {
						continue;
					}
					bound = true;
					const BYTE code = Keyboard::KeyCodeFromName(binding.key);
					if (code != 0 && keyboard.PushKey(code)) {
						target = held ? (std::max)(target, binding.value) : binding.value;
						held = true;
					}
				}
				if (!bound) {
					continue;
				}
				if (parameter.type == AnimationParameterType::kBool) {
					controller_->SetBool(parameter.name, held);
				} else {
					const float current = controller_->GetFloat(parameter.name);
					const float t = (std::min)(1.0f, deltaTime * 6.0f);
					controller_->SetFloat(parameter.name, current + (target - current) * t);
				}
			}
		}
		controller_->Update(deltaTime);
		object_->UpdateSpringBones(deltaTime); // Animator を直接進めたので、揺れものもここで
		for (const std::string& event : controller_->GetFiredEvents()) {
			if (eventHandler_) {
				eventHandler_(event);
			} else {
				DebugUtil::Log("[Animation] " + GetName() + ": イベント \"" + event + "\"（状態 " + controller_->GetStateName() + "）\n");
			}
		}
	} else {
		object_->UpdateAnimation(deltaTime);
		if (eventHandler_ != nullptr && object_->GetAnimator() != nullptr) {
			for (const std::string& event : object_->GetAnimator()->GetFiredEvents()) {
				eventHandler_(event);
			}
		}
	}
	ApplyExpressions(deltaTime, true); // アニメーションを進めた後の時間で、表情を当てる
	if (showBones_) {
		DrawBones();
	}
	if (showColliders_) {
		DrawColliders();
	}
}

void PlacedModel::LoadController() {
	loadedControllerPath_ = controllerPath_;
	loadedControllerRevision_ = GetAnimationControllerRevision(controllerPath_);
	controllerError_.clear();
	controller_.reset();
	Animator* animator = object_ != nullptr ? object_->GetAnimator() : nullptr;
	const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr;
	controllerModel_ = model;
	if (animator == nullptr || model == nullptr || controllerPath_.empty()) {
		return;
	}
	AnimationControllerDefinition definition;
	std::string error;
	if (!LoadAnimationController(controllerPath_, definition, error)) {
		controllerError_ = error;
		DebugUtil::Log("[Animation] " + GetName() + ": アニメーションの切り替えの設定を読めません: " + controllerPath_ + "（" + error + "）\n");
		return;
	}
	controller_ = std::make_unique<AnimationController>();
	controller_->Setup(definition, animator, [this](const std::string& file, const std::string& clip) { return ResolveClip(file, clip); });
	for (const std::string& warning : controller_->GetWarnings()) {
		DebugUtil::Log("[Animation] " + GetName() + ": " + warning + "\n");
	}
	playingAnimation_.clear();
}

bool PlacedModel::HasSkeleton() const {
	const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr;
	return model != nullptr && model->HasSkeleton();
}

std::shared_ptr<const AnimationClip> PlacedModel::ResolveClip(const std::string& file, const std::string& clip) const {
	const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr;
	if (model == nullptr || !model->HasSkeleton()) {
		return nullptr;
	}
	const std::vector<std::shared_ptr<const AnimationClip>>* clips = nullptr;
	if (file.empty()) {
		clips = &model->GetAnimations(); // モデルのファイルに入っているもの
	} else if (AssetFactory* assets = GetContext().assets) {
		if (std::shared_ptr<const AnimationSet> set = assets->GetModelManager()->LoadAnimationSet(file)) {
			clips = &model->GetClipsFor(*set); // モデルの骨に合わせたもの
		}
	}
	if (clips == nullptr || clips->empty()) {
		return nullptr;
	}
	if (clip.empty()) {
		RememberClipKey(file, clips->front());
		return clips->front();
	}
	for (const std::shared_ptr<const AnimationClip>& candidate : *clips) {
		if (candidate->name == clip) {
			RememberClipKey(file, candidate);
			return candidate;
		}
	}
	return nullptr;
}

std::vector<std::string> PlacedModel::GetAnimationNames(const std::string& file) const {
	std::vector<std::string> names;
	const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr;
	if (model == nullptr || !model->HasSkeleton()) {
		return names;
	}
	const std::vector<std::shared_ptr<const AnimationClip>>* clips = nullptr;
	if (file.empty()) {
		clips = &model->GetAnimations();
	} else if (AssetFactory* assets = GetContext().assets) {
		if (std::shared_ptr<const AnimationSet> set = assets->GetModelManager()->LoadAnimationSet(file)) {
			clips = &model->GetClipsFor(*set);
		}
	}
	if (clips != nullptr) {
		for (const std::shared_ptr<const AnimationClip>& clip : *clips) {
			names.push_back(clip->name);
		}
	}
	return names;
}

float PlacedModel::GetAnimationDuration(const std::string& file, const std::string& clip) const {
	const std::shared_ptr<const AnimationClip> found = ResolveClip(file, clip);
	return found != nullptr ? found->duration : 0.0f;
}

void PlacedModel::PreviewAnimation(const std::string& file, const std::string& clip, float time) {
	Animator* animator = object_ != nullptr ? object_->GetAnimator() : nullptr;
	const std::shared_ptr<const AnimationClip> found = ResolveClip(file, clip);
	if (animator == nullptr || found == nullptr) {
		return;
	}
	if (animator->GetClip() != found || animator->IsFading()) {
		animator->Play(found, false);
	}
	animator->SetPaused(true);
	animator->SetTime(time);
	animator->Evaluate();
	previewing_ = true;
	previewRequested_ = true;
	// 表情も、すぐにこの時間のものにする（一時停止・停止中は Update が呼ばれないため、ここで当てる）
	ApplyExpressions(0.0f, false);
}

bool PlacedModel::UpdatePreview() {
	if (!previewing_) {
		return false;
	}
	if (previewRequested_) {
		previewRequested_ = false; // 次のフレームも呼ばれたら、続ける
		return true;
	}
	// 確かめるのをやめた: 元の動きに戻す（切り替えなら今の状態を最初から、1つのアニメーションなら再生し直す）
	previewing_ = false;
	if (SpringBoneSystem* springs = object_->GetSpringBones()) {
		springs->Reset(); // 確かめていた姿勢から、揺れを始め直す
	}
	if (controller_ != nullptr) {
		(void)controller_->ChangeState(controller_->GetStateName(), 0.0f);
	} else {
		playingAnimation_.clear();
	}
	return false;
}

void PlacedModel::DrawControllerFields(InspectorFields& fields) {
	char text[160];
	std::snprintf(text, sizeof(text), "状態: %s（%.2f 秒）", controller_->GetStateName().c_str(), controller_->GetStateTime());
	fields.Text(text);
	// 値（ここで変えたものは保存しない。試す用）
	for (const AnimationParameter& parameter : controller_->GetParameters()) {
		switch (parameter.type) {
		case AnimationParameterType::kTrigger: {
			const std::string label = "トリガー: " + parameter.name + "##trigger_" + parameter.name;
			if (fields.Button(label.c_str())) {
				controller_->SetTrigger(parameter.name);
			}
			break;
		}
		case AnimationParameterType::kBool: {
			bool value = parameter.value != 0.0f;
			const std::string label = parameter.name + "##param_" + parameter.name;
			fields.Bool(label.c_str(), value);
			controller_->SetBool(parameter.name, value);
			break;
		}
		case AnimationParameterType::kFloat: {
			float value = parameter.value;
			const std::string label = parameter.name + "##param_" + parameter.name;
			fields.Float(label.c_str(), value, 0.01f);
			controller_->SetFloat(parameter.name, value);
			break;
		}
		}
	}
	// キーの割り当て
	for (const AnimationKeyBinding& binding : controller_->GetDefinition().keys) {
		std::snprintf(text, sizeof(text), "キー %s → %s", binding.key.c_str(), binding.trigger.c_str());
		fields.Text(text);
	}
}

void PlacedModel::ApplyAnimation() {
	Animator* animator = object_ != nullptr ? object_->GetAnimator() : nullptr;
	if (animator == nullptr) {
		playingAnimation_.clear();
		controller_.reset();
		return;
	}
	// 切り替えの設定があれば、それで動かす（ファイル・モデルが変わったら、作り直す）
	if (!controllerPath_.empty()) {
		if (controllerPath_ != loadedControllerPath_ || controllerModel_ != object_->GetModel().get() ||
			GetAnimationControllerRevision(controllerPath_) != loadedControllerRevision_) {
			LoadController();
		}
		if (controller_ != nullptr) {
			animator->SetPaused(!playAnimation_);
			return;
		}
	} else if (controller_ != nullptr || !loadedControllerPath_.empty()) {
		controller_.reset();
		loadedControllerPath_.clear();
		controllerError_.clear();
		playingAnimation_.clear(); // 1つのアニメーションの再生に戻す
	}
	// アニメーションのファイルを変えたとき、今の名前がそのファイルになければ、そのファイルの最初のアニメーションにする
	if (animationFile_ != loadedAnimationFile_) {
		loadedAnimationFile_ = animationFile_;
		if (FindClip(animationName_) == nullptr) {
			const std::vector<std::shared_ptr<const AnimationClip>>* clips = AvailableClips();
			animationName_ = (!animationFile_.empty() && clips != nullptr && !clips->empty()) ? clips->front()->name : std::string();
		}
	}
	// 名前・ファイルが変わったとき・モデルを差し替えて止まったときは、最初から再生し直す
	const std::string key = animationName_.empty() ? std::string() : animationFile_ + "#" + animationName_;
	const bool clipLost = !playingAnimation_.empty() && animator->GetClip() == nullptr;
	if (key != playingAnimation_ || clipLost) {
		std::shared_ptr<const AnimationClip> clip = FindClip(animationName_);
		if (clip != nullptr) {
			animator->Play(clip, loopAnimation_);
		} else {
			animator->Stop();
			animationName_.clear(); // 見つからないアニメーションの名前は、残さない
		}
		playingAnimation_ = clip != nullptr ? key : std::string();
	}
	animator->SetLoop(loopAnimation_);
	animator->SetSpeed(animationSpeed_);
	animator->SetPaused(!playAnimation_);
}

const std::vector<std::shared_ptr<const AnimationClip>>* PlacedModel::AvailableClips() const {
	const Model* model = object_ != nullptr ? object_->GetModel().get() : nullptr;
	if (model == nullptr || !model->HasSkeleton()) {
		return nullptr;
	}
	if (animationFile_.empty()) {
		return &model->GetAnimations(); // モデルのファイルに入っているもの
	}
	AssetFactory* assets = GetContext().assets;
	if (assets == nullptr) {
		return nullptr;
	}
	std::shared_ptr<const AnimationSet> set = assets->GetModelManager()->LoadAnimationSet(animationFile_);
	return set != nullptr ? &model->GetClipsFor(*set) : nullptr; // モデルの骨に合わせたもの
}

std::shared_ptr<const AnimationClip> PlacedModel::FindClip(const std::string& name) const {
	const std::vector<std::shared_ptr<const AnimationClip>>* clips = AvailableClips();
	if (clips == nullptr || name.empty()) {
		return nullptr;
	}
	for (const std::shared_ptr<const AnimationClip>& clip : *clips) {
		if (clip->name == name) {
			RememberClipKey(animationFile_, clip);
			return clip;
		}
	}
	return nullptr;
}

void PlacedModel::DrawBones() const {
	const Animator* animator = object_ != nullptr ? object_->GetAnimator() : nullptr;
	Framework* framework = GetContext().framework;
	if (animator == nullptr || framework == nullptr) {
		return;
	}
	DebugDraw* debugDraw = framework->GetDebugDraw();
	const WorldTransform& transform = GetTransform();
	const Matrix4x4 objectWorld = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	std::vector<BoneShape> shapes;
	BuildBoneShapes(*animator, objectWorld, object_->GetModel()->GetHumanBones(), shapes);

	// Blender の八面体の骨: 根元 → いちばん太いところ（4 つの角）→ 先。根元と先に、小さな球
	constexpr Vector4 kBoneColor = { 1.0f, 0.55f, 0.15f, 1.0f };  // Blender の、選んだ骨のオレンジ
	constexpr Vector4 kJointColor = { 0.85f, 0.85f, 0.85f, 1.0f };
	const bool depthTest = debugDraw->IsDepthTest();
	debugDraw->SetDepthTest(!bonesInFront_);
	for (const BoneShape& bone : shapes) {
		const Vector3 direction = { bone.tail.x - bone.head.x, bone.tail.y - bone.head.y, bone.tail.z - bone.head.z };
		const Vector3 ring = { bone.head.x + direction.x * kBoneWidestRatio, bone.head.y + direction.y * kBoneWidestRatio, bone.head.z + direction.z * kBoneWidestRatio };
		const Vector3 corners[4] = {
			{ ring.x + bone.axisX.x, ring.y + bone.axisX.y, ring.z + bone.axisX.z },
			{ ring.x + bone.axisZ.x, ring.y + bone.axisZ.y, ring.z + bone.axisZ.z },
			{ ring.x - bone.axisX.x, ring.y - bone.axisX.y, ring.z - bone.axisX.z },
			{ ring.x - bone.axisZ.x, ring.y - bone.axisZ.y, ring.z - bone.axisZ.z },
		};
		for (int c = 0; c < 4; ++c) {
			debugDraw->Line(bone.head, corners[c], kBoneColor);
			debugDraw->Line(corners[c], bone.tail, kBoneColor);
			debugDraw->Line(corners[c], corners[(c + 1) % 4], kBoneColor);
		}
		const float jointRadius = bone.length * kBoneWidestRatio * 0.5f;
		debugDraw->Sphere(bone.head, jointRadius, kJointColor, 8);
		debugDraw->Sphere(bone.tail, jointRadius * 0.7f, kJointColor, 8);
	}
	debugDraw->SetDepthTest(depthTest);
}

void PlacedModel::ApplyAssets() {
	AssetFactory* assets = GetContext().assets;
	if (assets == nullptr) {
		return;
	}
	ModelManager* models = assets->GetModelManager();
	const bool modelChanged = object_ == nullptr || modelPath_ != loadedModelPath_;
	if (modelChanged) {
		// モデル（空なら箱）。読み込めなかったときは、ModelManager が球で代わりにする
		std::shared_ptr<Model> model = modelPath_.empty() ? models->GetPrimitive(PrimitiveType::kBox) : models->LoadModel(modelPath_);
		if (object_ == nullptr) {
			object_ = assets->CreateObject3d(model);
		} else {
			object_->SetModel(model);
		}
		loadedModelPath_ = modelPath_;
	}
	if (modelChanged || texturePath_ != loadedTexturePath_) {
		// テクスチャ（空ならモデルのもの）
		const TextureHandle texture = texturePath_.empty() ? object_->GetModel()->GetTexture() : assets->LoadTexture(texturePath_);
		object_->SetTextureHandle(texture.gpuHandle);
		loadedTexturePath_ = texturePath_;
	}
}

void PlacedModel::Sync() const {
	if (object_ == nullptr) {
		return;
	}
	const WorldTransform& transform = GetTransform();
	object_->GetTranslate() = transform.translate;
	object_->GetRotate() = transform.rotate;
	object_->GetScale() = transform.scale;
	object_->SetColor(color_);
	object_->GetMaterial().SetEnableLighting(lighting_);
	object_->GetMaterial().GetShininess() = shininess_;
	object_->SetToonShade(toonShadeShift_, toonShadeColor_);

	// 輪郭線: 自動なら、ファイルに輪郭線があればその設定、なければ、トゥーン（VRM）のモデルだけ、すべてに付ける
	Object3d::OutlineMode outline = Object3d::OutlineMode::kNone;
	switch (outlineMode_) {
	case 1: outline = Object3d::OutlineMode::kFile; break;
	case 2: outline = Object3d::OutlineMode::kAll; break;
	case 3: outline = Object3d::OutlineMode::kNone; break;
	default:
		if (const Model* model = object_->GetModel().get()) {
			bool fileOutline = false;
			bool toon = false;
			for (const std::unique_ptr<ModelPart>& part : model->GetParts()) {
				fileOutline = fileOutline || part->outlineMode != GltfOutlineMode::kNone;
				toon = toon || part->toon;
			}
			outline = fileOutline ? Object3d::OutlineMode::kFile : toon ? Object3d::OutlineMode::kAll : Object3d::OutlineMode::kNone;
		}
		break;
	}
	object_->SetOutline(outline, outlineWidth_, outlineWidthScale_, outlineColor_);
	object_->SetShadow(shadow_, shadowOpacity_, shadowHeight_);
}

void PlacedModel::Draw() {
	if (object_ == nullptr) {
		return;
	}
	Sync();
	object_->Draw();
}

std::optional<InspectorBounds> PlacedModel::GetInspectorBounds() const {
	if (object_ == nullptr) {
		return PlacedObject::GetInspectorBounds();
	}
	Sync();
	return object_->GetInspectorBounds();
}

} // namespace Engine
