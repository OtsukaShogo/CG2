#include "AnimationControllerEditor.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>

#include "Core/DebugUtil.h"
#include "Editor/AssetCatalog.h"
#ifdef USE_IMGUI
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする
#include "Editor/InspectorFields.h"
#include "Input/Keyboard.h"
#include "Scene/PlacedModel.h"
#include "Scene/ScenePlacement.h"
#endif

namespace Engine {

namespace {

	constexpr size_t kMaxUndoSteps = 100;

	// UTF-8 の文字列から、ファイルのパスを作る
	std::filesystem::path ToFilePath(const std::string& utf8) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
	}

	// 新しいファイルの中身（状態が 1つ）
	AnimationControllerDefinition MakeNewDefinition() {
		AnimationControllerDefinition definition;
		AnimationStateDefinition idle;
		idle.name = "Idle";
		definition.states.push_back(idle);
		definition.start = idle.name;
		return definition;
	}

	// 名前を、ほかと重ならないようにする（"Name" → "Name2" ...）
	template <typename Exists>
	std::string UniqueName(const std::string& base, Exists exists) {
		if (!exists(base)) {
			return base;
		}
		for (int i = 2;; ++i) {
			const std::string candidate = base + std::to_string(i);
			if (!exists(candidate)) {
				return candidate;
			}
		}
	}

} // namespace

// ---- ファイル・元に戻す（どのビルドでも） ----

void AnimationControllerEditor::Open(const std::string& path, const std::string& previewModel) {
	open_ = true;
	focusRequested_ = true;
	if (path == path_ && !path_.empty()) {
		if (!previewModel.empty()) {
			previewModel_ = previewModel;
		}
		return; // もう開いている
	}
	if (HasUnsavedChanges()) {
		// 保存していない変更がある: 開く前に、どうするか聞く
		confirmRequested_ = true;
		pendingPath_ = path;
		pendingPreviewModel_ = previewModel;
		return;
	}
	if (LoadFile(path)) {
		previewModel_ = previewModel;
	}
}

std::string AnimationControllerEditor::CreateNew(const std::string& folder) {
	// "NewController.controller.json"、あれば "NewController2.controller.json" ...
	const std::string name = UniqueName(kNewFileName, [&](const std::string& candidate) {
		std::error_code ec;
		return std::filesystem::exists(ToFilePath(folder + "/" + candidate + ".controller.json"), ec);
	});
	const std::string path = folder + "/" + name + ".controller.json";
	std::string error;
	if (!SaveAnimationController(path, MakeNewDefinition(), error)) {
		DebugUtil::Log("[Animation] " + error + "\n");
		return std::string();
	}
	DebugUtil::Log("[Animation] 新しいアニメーションの切り替えを作りました: " + path + "\n");
	Open(path);
	return path;
}

bool AnimationControllerEditor::LoadFile(const std::string& path) {
	std::string text;
	std::string error;
	AnimationControllerDefinition definition;
	std::vector<std::string> issues;
	if (!ReadAnimationControllerFile(path, text, error) || !ReadAnimationController(text, definition, error, &issues)) {
		// 読めなかった: 前のファイルを開いたままにする
		DebugUtil::Log("[Animation] アニメーションの切り替えを開けません: " + path + "（" + error + "）\n");
		loadError_ = error;
		return false;
	}
	path_ = path;
	definition_ = std::move(definition);
	readIssues_ = std::move(issues);
	loadError_.clear();
	committed_ = CurrentText();
	saved_ = committed_;
	undoSteps_.clear();
	redoSteps_.clear();
	revision_ = GetAnimationControllerRevision(path);
	previewState_ = -1;
	capturingKey_ = -1;
	return true;
}

bool AnimationControllerEditor::Save() {
	if (path_.empty()) {
		return false;
	}
	CommitChanges();
	std::string error;
	if (!SaveAnimationController(path_, definition_, error)) {
		DebugUtil::Log("[Animation] " + error + "\n");
		return false;
	}
	saved_ = committed_;
	readIssues_.clear(); // 書き直したので、読めなかったものは、もうない
	revision_ = GetAnimationControllerRevision(path_);
	const std::vector<std::string> issues = GetIssues();
	DebugUtil::Log("[Animation] 保存しました: " + path_ +
		(issues.empty() ? std::string("（使っているモデルに反映します）\n") : "（まちがいが " + std::to_string(issues.size()) + " つあるので、直すまでモデルでは使われません）\n"));
	return true;
}

bool AnimationControllerEditor::HasUnsavedChanges() const {
	return !path_.empty() && CurrentText() != saved_;
}

void AnimationControllerEditor::CommitChanges() {
	const std::string current = CurrentText();
	if (current == committed_) {
		return;
	}
	undoSteps_.push_back(committed_);
	if (undoSteps_.size() > kMaxUndoSteps) {
		undoSteps_.erase(undoSteps_.begin());
	}
	redoSteps_.clear();
	committed_ = current;
}

void AnimationControllerEditor::Reset() {
	if (path_.empty()) {
		return;
	}
	CommitChanges(); // 今の変更を記録してから（Ctrl+Z で、リセットの前に戻せるように）
	if (committed_ == saved_) {
		return;
	}
	undoSteps_.push_back(committed_);
	if (undoSteps_.size() > kMaxUndoSteps) {
		undoSteps_.erase(undoSteps_.begin());
	}
	redoSteps_.clear();
	ApplyText(saved_);
	renameFrom_.clear();
	capturingKey_ = -1;
}

void AnimationControllerEditor::Undo() {
	CommitChanges(); // 記録していない変更があれば、先に記録する
	if (undoSteps_.empty()) {
		return;
	}
	redoSteps_.push_back(committed_);
	const std::string text = undoSteps_.back();
	undoSteps_.pop_back();
	ApplyText(text);
}

void AnimationControllerEditor::Redo() {
	if (redoSteps_.empty()) {
		return;
	}
	CommitChanges();
	undoSteps_.push_back(committed_);
	const std::string text = redoSteps_.back();
	redoSteps_.pop_back();
	ApplyText(text);
}

void AnimationControllerEditor::ApplyText(const std::string& text) {
	AnimationControllerDefinition definition;
	std::string error;
	if (ReadAnimationController(text, definition, error)) {
		definition_ = std::move(definition);
	}
	committed_ = CurrentText();
	if (previewState_ >= static_cast<int>(definition_.states.size())) {
		previewState_ = -1;
	}
}

std::vector<std::string> AnimationControllerEditor::GetIssues() const {
	std::vector<std::string> issues = readIssues_;
	std::vector<std::string> invalid = ValidateAnimationController(definition_);
	issues.insert(issues.end(), invalid.begin(), invalid.end());
	return issues;
}

void AnimationControllerEditor::RenameState(const std::string& from, const std::string& to) {
	if (from == to || from.empty()) {
		return;
	}
	if (definition_.start == from) {
		definition_.start = to;
	}
	for (AnimationTransition& transition : definition_.transitions) {
		if (transition.from == from) {
			transition.from = to;
		}
		if (transition.to == from) {
			transition.to = to;
		}
	}
}

void AnimationControllerEditor::RenameParameter(const std::string& from, const std::string& to) {
	if (from == to || from.empty()) {
		return;
	}
	for (AnimationTransition& transition : definition_.transitions) {
		for (AnimationCondition& condition : transition.conditions) {
			if (condition.parameter == from) {
				condition.parameter = to;
			}
		}
	}
	for (AnimationKeyBinding& binding : definition_.keys) {
		if (binding.trigger == from) {
			binding.trigger = to;
		}
	}
	for (AnimationStateDefinition& state : definition_.states) {
		if (state.blendParameter == from) {
			state.blendParameter = to;
		}
	}
}

void AnimationControllerEditor::RemoveState(size_t index) {
	const std::string name = definition_.states[index].name;
	definition_.states.erase(definition_.states.begin() + static_cast<std::ptrdiff_t>(index));
	// その状態への・からの切り替えも消す
	std::erase_if(definition_.transitions, [&](const AnimationTransition& transition) {
		return transition.from == name || transition.to == name;
	});
	if (definition_.start == name) {
		definition_.start = definition_.states.empty() ? std::string() : definition_.states.front().name;
	}
	if (previewState_ == static_cast<int>(index)) {
		previewState_ = -1;
	} else if (previewState_ > static_cast<int>(index)) {
		--previewState_;
	}
}

// ---- 画面 ----

#ifdef USE_IMGUI

namespace {

	// キーの名前（Keyboard::KeyCodeFromName と同じ名前）と、ImGui のキー（押したキーを入れるのに使う）
	struct KeyName {
		ImGuiKey key;
		const char* name;
	};
	constexpr KeyName kKeyNames[] = {
		{ ImGuiKey_Space, "Space" }, { ImGuiKey_Enter, "Enter" }, { ImGuiKey_Escape, "Escape" }, { ImGuiKey_Tab, "Tab" }, { ImGuiKey_Backspace, "Backspace" },
		{ ImGuiKey_UpArrow, "Up" }, { ImGuiKey_DownArrow, "Down" }, { ImGuiKey_LeftArrow, "Left" }, { ImGuiKey_RightArrow, "Right" },
		{ ImGuiKey_LeftShift, "LeftShift" }, { ImGuiKey_RightShift, "RightShift" }, { ImGuiKey_LeftCtrl, "LeftControl" }, { ImGuiKey_RightCtrl, "RightControl" },
		{ ImGuiKey_LeftAlt, "LeftAlt" }, { ImGuiKey_RightAlt, "RightAlt" },
		{ ImGuiKey_A, "A" }, { ImGuiKey_B, "B" }, { ImGuiKey_C, "C" }, { ImGuiKey_D, "D" }, { ImGuiKey_E, "E" }, { ImGuiKey_F, "F" }, { ImGuiKey_G, "G" },
		{ ImGuiKey_H, "H" }, { ImGuiKey_I, "I" }, { ImGuiKey_J, "J" }, { ImGuiKey_K, "K" }, { ImGuiKey_L, "L" }, { ImGuiKey_M, "M" }, { ImGuiKey_N, "N" },
		{ ImGuiKey_O, "O" }, { ImGuiKey_P, "P" }, { ImGuiKey_Q, "Q" }, { ImGuiKey_R, "R" }, { ImGuiKey_S, "S" }, { ImGuiKey_T, "T" }, { ImGuiKey_U, "U" },
		{ ImGuiKey_V, "V" }, { ImGuiKey_W, "W" }, { ImGuiKey_X, "X" }, { ImGuiKey_Y, "Y" }, { ImGuiKey_Z, "Z" },
		{ ImGuiKey_0, "0" }, { ImGuiKey_1, "1" }, { ImGuiKey_2, "2" }, { ImGuiKey_3, "3" }, { ImGuiKey_4, "4" },
		{ ImGuiKey_5, "5" }, { ImGuiKey_6, "6" }, { ImGuiKey_7, "7" }, { ImGuiKey_8, "8" }, { ImGuiKey_9, "9" },
		{ ImGuiKey_F1, "F1" }, { ImGuiKey_F2, "F2" }, { ImGuiKey_F3, "F3" }, { ImGuiKey_F4, "F4" }, { ImGuiKey_F5, "F5" }, { ImGuiKey_F6, "F6" },
		{ ImGuiKey_F7, "F7" }, { ImGuiKey_F8, "F8" }, { ImGuiKey_F9, "F9" }, { ImGuiKey_F10, "F10" }, { ImGuiKey_F11, "F11" }, { ImGuiKey_F12, "F12" },
	};

	constexpr const char* kTypeLabels[] = { "トリガー", "オン・オフ", "数" };
	constexpr const char* kBoolOpLabels[] = { "オン", "オフ" };
	constexpr AnimationConditionOp kFloatOps[] = {
		AnimationConditionOp::kGreater, AnimationConditionOp::kLess, AnimationConditionOp::kGreaterEqual,
		AnimationConditionOp::kLessEqual, AnimationConditionOp::kEqual, AnimationConditionOp::kNotEqual,
	};
	constexpr const char* kFloatOpLabels[] = { ">", "<", ">=", "<=", "==", "!=" };

	const ImVec4 kErrorColor = ImVec4(1.0f, 0.45f, 0.4f, 1.0f);
	const ImVec4 kOkColor = ImVec4(0.53f, 0.85f, 0.77f, 1.0f);

	// std::string を編集する入力欄（変えたら true）
	bool InputString(const char* label, std::string& value, float width = 0.0f) {
		char buffer[256];
		std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
		if (width != 0.0f) {
			ImGui::SetNextItemWidth(width);
		}
		if (ImGui::InputText(label, buffer, sizeof(buffer))) {
			value = buffer;
			return true;
		}
		return false;
	}

	// 一覧から 1つを選ぶ（選んだら true）
	bool ComboString(const char* label, std::string& value, const std::vector<std::string>& options, float width, const char* emptyLabel = nullptr) {
		ImGui::SetNextItemWidth(width);
		const std::string preview = value.empty() && emptyLabel != nullptr ? std::string(emptyLabel) : value;
		bool changed = false;
		if (ImGui::BeginCombo(label, preview.c_str())) {
			if (emptyLabel != nullptr && ImGui::Selectable(emptyLabel, value.empty())) {
				value.clear();
				changed = true;
			}
			for (const std::string& option : options) {
				if (ImGui::Selectable(option.c_str(), option == value)) {
					value = option;
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		return changed;
	}

	// 小さな「消す」ボタン（押したら true）
	bool RemoveButton(const char* tooltip) {
		const bool pressed = ImGui::SmallButton("x");
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s", tooltip);
		}
		return pressed;
	}

} // namespace

void AnimationControllerEditor::Draw(ScenePlacement* placement) {
	if (!open_) {
		focused_ = false;
		return;
	}
	// 外でファイルを書き換えたら、保存していない変更がなければ読み直す
	if (!path_.empty() && GetAnimationControllerRevision(path_) != revision_) {
		if (!HasUnsavedChanges()) {
			std::string text;
			std::string error;
			if (ReadAnimationControllerFile(path_, text, error)) {
				AnimationControllerDefinition definition;
				if (ReadAnimationController(text, definition, error) && WriteAnimationController(definition) != CurrentText()) {
					const std::string keepPreview = previewModel_;
					(void)LoadFile(path_);
					previewModel_ = keepPreview;
				}
			}
		}
		revision_ = GetAnimationControllerRevision(path_);
	}

	ImGui::SetNextWindowSize(ImVec2(620.0f, 680.0f), ImGuiCond_FirstUseEver);
	if (focusRequested_) {
		ImGui::SetNextWindowFocus();
		focusRequested_ = false;
	}
	const std::string title = (path_.empty() ? std::string("アニメーションの切り替え") : "アニメーションの切り替え - " + AssetCatalog::FileNameOf(path_) + (HasUnsavedChanges() ? " *" : "")) +
		"###AnimationControllerEditor";
	previewThisFrameState_ = -1;
	if (ImGui::Begin(title.c_str(), &open_)) {
		focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		if (path_.empty()) {
			ImGui::TextWrapped("コンテンツブラウザで .controller.json をダブルクリックすると、ここで編集できます。"
				"新しく作るときは、コンテンツブラウザの何もないところを右クリックして「新しいアニメーションの切り替え」を選びます。");
		} else {
			frameModel_ = FindPreviewModel(placement);
			DrawToolbar(placement);
			DrawIssues();
			ImGui::Separator();
			if (ImGui::BeginTabBar("##tabs")) {
				const std::string statesLabel = "状態 (" + std::to_string(definition_.states.size()) + ")###states";
				const std::string parametersLabel = "値 (" + std::to_string(definition_.parameters.size()) + ")###parameters";
				const std::string transitionsLabel = "切り替え (" + std::to_string(definition_.transitions.size()) + ")###transitions";
				const std::string keysLabel = "キー (" + std::to_string(definition_.keys.size()) + ")###keys";
				if (ImGui::BeginTabItem(statesLabel.c_str())) {
					DrawStates();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(parametersLabel.c_str())) {
					DrawParameters();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(transitionsLabel.c_str())) {
					DrawTransitions();
					ImGui::EndTabItem();
				}
				if (ImGui::BeginTabItem(keysLabel.c_str())) {
					DrawKeys();
					ImGui::EndTabItem();
				}
				ImGui::EndTabBar();
			}
		}
		DrawConfirmPopup();
		DrawResetPopup();
	} else {
		focused_ = false;
	}
	ImGui::End();
	if (!open_) {
		capturingKey_ = -1;
	}

	frameModel_ = nullptr;
	// 姿勢を確かめる（「姿勢を確かめる」をオンにした状態、またはイベントの時間を動かしている間）
	if (previewThisFrameState_ < 0 && previewState_ >= 0 && open_) {
		previewThisFrameState_ = previewState_;
		previewThisFrameTime_ = previewTime_;
	}
	if (previewThisFrameState_ >= 0 && previewThisFrameState_ < static_cast<int>(definition_.states.size())) {
		if (PlacedModel* model = FindPreviewModel(placement)) {
			const AnimationStateDefinition& state = definition_.states[static_cast<size_t>(previewThisFrameState_)];
			model->PreviewAnimation(state.file, state.clip, previewThisFrameTime_);
		}
	}

	// 項目を離したら、そこまでの変更を 1つの操作として記録する
	if (!ImGui::IsAnyItemActive()) {
		CommitChanges();
	}
}

void AnimationControllerEditor::ExpressionButton(const std::string& file, const std::string& clip) {
	const bool usable = frameModel_ != nullptr && !frameModel_->GetModelPath().empty() && openExpressionTimeline_ != nullptr;
	ImGui::BeginDisabled(!usable);
	if (ImGui::SmallButton("表情")) {
		openExpressionTimeline_(frameModel_->GetModelPath(), frameModel_->GetName(), file, clip);
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip(usable ? "このアニメーションの決まった時間に、表情を変える（確かめるモデルの、モデルのファイルごと）"
			: "確かめるモデル（VRM など）を、今のシーンに置くと使えます");
	}
}

PlacedModel* AnimationControllerEditor::FindPreviewModel(ScenePlacement* placement) {
	if (placement == nullptr) {
		return nullptr;
	}
	PlacedModel* usingThis = nullptr;
	PlacedModel* anySkeleton = nullptr;
	for (PlacedObject* object : placement->GetObjects()) {
		PlacedModel* model = dynamic_cast<PlacedModel*>(object);
		if (model == nullptr || !model->HasSkeleton()) {
			continue;
		}
		if (!previewModel_.empty() && model->GetName() == previewModel_) {
			return model;
		}
		if (usingThis == nullptr && model->GetControllerPath() == path_) {
			usingThis = model;
		}
		if (anySkeleton == nullptr) {
			anySkeleton = model;
		}
	}
	return usingThis != nullptr ? usingThis : anySkeleton;
}

void AnimationControllerEditor::DrawToolbar(ScenePlacement* placement) {
	ImGui::TextDisabled("%s", path_.c_str());
	ImGui::BeginDisabled(!HasUnsavedChanges());
	if (ImGui::Button("保存")) {
		(void)Save();
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("Ctrl+S（保存すると、このファイルを使っているモデルが読み直す）");
	}
	ImGui::SameLine();
	ImGui::BeginDisabled(!HasUnsavedChanges());
	if (ImGui::Button("リセット")) {
		resetRequested_ = true;
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("最後に保存した状態に戻す（保存していない変更は消える。Ctrl+Z で、リセットの前に戻せる）");
	}

	// 姿勢を確かめるモデル
	ImGui::SameLine(0.0f, 20.0f);
	std::vector<std::string> models;
	if (placement != nullptr) {
		for (PlacedObject* object : placement->GetObjects()) {
			if (PlacedModel* model = dynamic_cast<PlacedModel*>(object); model != nullptr && model->HasSkeleton()) {
				models.push_back(model->GetName());
			}
		}
	}
	PlacedModel* target = FindPreviewModel(placement);
	std::string current = target != nullptr ? target->GetName() : std::string();
	if (ComboString("確かめるモデル", current, models, 140.0f, "（なし）")) {
		previewModel_ = current;
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("アニメーションの名前の一覧と、姿勢を確かめるのに使う、置いたモデル（骨のあるもの）");
	}
}

void AnimationControllerEditor::DrawIssues() {
	std::vector<std::string> issues = GetIssues();
	for (const AnimationKeyBinding& binding : definition_.keys) {
		if (!binding.key.empty() && Keyboard::KeyCodeFromName(binding.key) == 0) {
			issues.push_back("キー \"" + binding.key + "\" はわかりません");
		}
	}
	if (issues.empty()) {
		ImGui::TextColored(kOkColor, "まちがいはありません");
		return;
	}
	ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
	for (const std::string& issue : issues) {
		ImGui::Bullet();
		ImGui::TextWrapped("%s", issue.c_str());
	}
	ImGui::PopStyleColor();
	ImGui::TextDisabled("（保存はできます。直すまで、モデルでは使われません）");
}

void AnimationControllerEditor::DrawStates() {
	std::vector<std::string> stateNames;
	for (const AnimationStateDefinition& state : definition_.states) {
		stateNames.push_back(state.name);
	}
	ComboString("最初の状態", definition_.start, stateNames, 200.0f);
	if (frameModel_ == nullptr) {
		ImGui::TextDisabled("（骨のあるモデルを置くと、アニメーションの名前を一覧から選べ、姿勢を確かめられます）");
	}

	int removeIndex = -1;
	int moveFrom = -1;
	int moveTo = -1;
	for (size_t i = 0; i < definition_.states.size(); ++i) {
		AnimationStateDefinition& state = definition_.states[i];
		ImGui::PushID(static_cast<int>(i));
		ImGui::Separator();

		// 名前（変えたら、切り替え・最初の状態の名前も変える）・並べ替え・消す
		ImGui::TextDisabled("%s", state.name == definition_.start ? "最初" : "    ");
		ImGui::SameLine();
		InputString("##name", state.name, 180.0f);
		if (ImGui::IsItemActivated()) {
			renameFrom_ = state.name;
		}
		if (ImGui::IsItemDeactivatedAfterEdit()) {
			RenameState(renameFrom_, state.name);
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(i == 0);
		if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
			moveFrom = static_cast<int>(i);
			moveTo = static_cast<int>(i) - 1;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(i + 1 >= definition_.states.size());
		if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
			moveFrom = static_cast<int>(i);
			moveTo = static_cast<int>(i) + 1;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (RemoveButton("この状態と、この状態への・からの切り替えを消す")) {
			removeIndex = static_cast<int>(i);
		}

		ImGui::Indent();
		InspectorFields fields(InspectorFields::Mode::kDraw);
		// 値で混ぜる（歩く・走るなど）
		bool blend = state.IsBlend();
		if (ImGui::Checkbox("値で混ぜる（ブレンド）", &blend)) {
			if (blend) {
				std::string floatName;
				for (const AnimationParameter& parameter : definition_.parameters) {
					if (parameter.type == AnimationParameterType::kFloat) {
						floatName = parameter.name;
						break;
					}
				}
				state.blendParameter = floatName.empty() ? std::string("Speed") : floatName;
				if (state.blendClips.empty()) {
					state.blendClips.push_back({ state.file, state.clip, 0.0f });
				}
				if (previewState_ == static_cast<int>(i)) {
					previewState_ = -1;
				}
			} else {
				state.blendParameter.clear();
			}
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("数の値（速さなど）で、いくつかのアニメーションを混ぜる。値が threshold のとき、そのアニメーションだけになり、間は近い 2 つを混ぜる");
		}
		if (state.IsBlend()) {
			std::vector<std::string> floatNames;
			for (const AnimationParameter& parameter : definition_.parameters) {
				if (parameter.type == AnimationParameterType::kFloat) {
					floatNames.push_back(parameter.name);
				}
			}
			ComboString("混ぜる値", state.blendParameter, floatNames, 160.0f);
			if (floatNames.empty() || definition_.FindParameter(state.blendParameter) == nullptr) {
				ImGui::SameLine();
				if (ImGui::SmallButton("この名前で、数の値を足す")) {
					definition_.parameters.push_back({ state.blendParameter.empty() ? std::string("Speed") : state.blendParameter, AnimationParameterType::kFloat, 0.0f });
					state.blendParameter = definition_.parameters.back().name;
				}
			}
			int removeClip = -1;
			for (size_t c = 0; c < state.blendClips.size(); ++c) {
				AnimationStateDefinition::BlendClip& entry = state.blendClips[c];
				ImGui::PushID(static_cast<int>(c) + 1000);
				ImGui::SetNextItemWidth(80.0f);
				ImGui::DragFloat("##threshold", &entry.threshold, 0.05f, 0.0f, 0.0f, "%.2f");
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("値がこのとき、このアニメーションだけになる");
				}
				ImGui::SameLine();
				ImGui::PushItemWidth(200.0f);
				fields.Asset("##blendFile", entry.file, AssetKind::kAnimation);
				ImGui::PopItemWidth();
				ImGui::SameLine();
				const std::vector<std::string> blendNames = frameModel_ != nullptr ? frameModel_->GetAnimationNames(entry.file) : std::vector<std::string>();
				if (!blendNames.empty()) {
					ComboString("##blendClip", entry.clip, blendNames, 180.0f, "（最初のもの）");
				} else {
					InputString("##blendClip", entry.clip, 180.0f);
				}
				ImGui::SameLine();
				ExpressionButton(entry.file, entry.clip);
				ImGui::SameLine();
				if (RemoveButton("このアニメーションを、混ぜるものから外す")) {
					removeClip = static_cast<int>(c);
				}
				ImGui::PopID();
			}
			if (removeClip >= 0) {
				state.blendClips.erase(state.blendClips.begin() + removeClip);
			}
			if (ImGui::SmallButton("+ 混ぜるアニメーション")) {
				AnimationStateDefinition::BlendClip entry;
				if (!state.blendClips.empty()) {
					entry.file = state.blendClips.back().file;
					entry.threshold = state.blendClips.back().threshold + 1.0f;
				}
				state.blendClips.push_back(entry);
			}
			ImGui::Checkbox("ループ", &state.loop);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(120.0f);
			ImGui::DragFloat("速さ", &state.speed, 0.01f, -4.0f, 4.0f, "%.2f");
			ImGui::TextDisabled("（値で混ぜる状態では、イベントと「姿勢を確かめる」は使えません）");
			ImGui::Unindent();
			ImGui::PopID();
			continue;
		}

		// アニメーション: ファイル（コンテンツブラウザからドラッグ）と名前
		ImGui::PushItemWidth(260.0f);
		fields.Asset("ファイル##file", state.file, AssetKind::kAnimation);
		ImGui::PopItemWidth();
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("空なら、モデルのファイルに入っているアニメーション");
		}
		const std::vector<std::string> clips = frameModel_ != nullptr ? frameModel_->GetAnimationNames(state.file) : std::vector<std::string>();
		if (!clips.empty()) {
			ComboString("アニメーション", state.clip, clips, 260.0f, "（最初のもの）");
		} else {
			InputString("アニメーション（名前）", state.clip, 260.0f);
		}
		ImGui::Checkbox("ループ", &state.loop);
		ImGui::SameLine();
		ImGui::SetNextItemWidth(120.0f);
		ImGui::DragFloat("速さ", &state.speed, 0.01f, -4.0f, 4.0f, "%.2f");
		ImGui::SameLine();
		ExpressionButton(state.file, state.clip);

		// 姿勢を確かめる（時間を動かす）
		const float duration = frameModel_ != nullptr ? frameModel_->GetAnimationDuration(state.file, state.clip) : 0.0f;
		bool previewing = previewState_ == static_cast<int>(i);
		ImGui::BeginDisabled(frameModel_ == nullptr || duration <= 0.0f);
		if (ImGui::Checkbox("姿勢を確かめる", &previewing)) {
			previewState_ = previewing ? static_cast<int>(i) : -1;
			previewTime_ = 0.0f;
		}
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("オンの間、確かめるモデルを、この時間の姿勢にする（ゲームの動きは止まる）");
		}
		if (previewing && duration > 0.0f) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(220.0f);
			previewTime_ = std::clamp(previewTime_, 0.0f, duration);
			ImGui::SliderFloat("##previewTime", &previewTime_, 0.0f, duration, "%.2f 秒");
			ImGui::SameLine();
			if (ImGui::SmallButton("この時間にイベント")) {
				state.events.push_back({ previewTime_, UniqueName("Event", [&](const std::string& name) {
					return std::any_of(state.events.begin(), state.events.end(), [&](const AnimationEvent& e) { return e.name == name; });
				}) });
			}
		} else if (duration > 0.0f) {
			ImGui::SameLine();
			ImGui::TextDisabled("長さ %.2f 秒", duration);
		}

		// イベント（時間を動かしている間は、その時間の姿勢を確かめる）
		if (ImGui::TreeNodeEx("##events", ImGuiTreeNodeFlags_DefaultOpen, "イベント (%d)", static_cast<int>(state.events.size()))) {
			int removeEvent = -1;
			for (size_t e = 0; e < state.events.size(); ++e) {
				AnimationEvent& event = state.events[e];
				ImGui::PushID(static_cast<int>(e));
				ImGui::SetNextItemWidth(110.0f);
				ImGui::DragFloat("##time", &event.time, 0.01f, 0.0f, duration > 0.0f ? duration : 1000.0f, "%.2f 秒");
				if (ImGui::IsItemActive() && frameModel_ != nullptr) {
					previewThisFrameState_ = static_cast<int>(i);
					previewThisFrameTime_ = event.time;
				}
				if (ImGui::IsItemHovered()) {
					ImGui::SetTooltip("ドラッグしている間、確かめるモデルを、この時間の姿勢にする");
				}
				ImGui::SameLine();
				InputString("##eventName", event.name, 180.0f);
				ImGui::SameLine();
				if (RemoveButton("このイベントを消す")) {
					removeEvent = static_cast<int>(e);
				}
				ImGui::PopID();
			}
			if (removeEvent >= 0) {
				state.events.erase(state.events.begin() + removeEvent);
			}
			if (ImGui::SmallButton("+ イベント")) {
				state.events.push_back({ 0.0f, UniqueName("Event", [&](const std::string& name) {
					return std::any_of(state.events.begin(), state.events.end(), [&](const AnimationEvent& e) { return e.name == name; });
				}) });
			}
			ImGui::TreePop();
		}
		ImGui::Unindent();
		ImGui::PopID();
	}

	if (moveFrom >= 0) {
		std::swap(definition_.states[static_cast<size_t>(moveFrom)], definition_.states[static_cast<size_t>(moveTo)]);
		if (previewState_ == moveFrom) {
			previewState_ = moveTo;
		} else if (previewState_ == moveTo) {
			previewState_ = moveFrom;
		}
	}
	if (removeIndex >= 0) {
		RemoveState(static_cast<size_t>(removeIndex));
	}
	ImGui::Separator();
	if (ImGui::Button("+ 状態を足す")) {
		AnimationStateDefinition state;
		state.name = UniqueName("State", [&](const std::string& name) { return definition_.FindState(name) != nullptr; });
		definition_.states.push_back(state);
		if (definition_.start.empty()) {
			definition_.start = state.name;
		}
	}
}

void AnimationControllerEditor::DrawParameters() {
	ImGui::TextDisabled("トリガー: 1回だけ（切り替えに使うと戻る）/ オン・オフ / 数。ゲームのコードからは SetTrigger・SetBool・SetFloat で変える");
	int removeIndex = -1;
	if (ImGui::BeginTable("##parameters", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
		ImGui::TableSetupColumn("名前", ImGuiTableColumnFlags_WidthFixed, 180.0f);
		ImGui::TableSetupColumn("種類", ImGuiTableColumnFlags_WidthFixed, 110.0f);
		ImGui::TableSetupColumn("最初の値", ImGuiTableColumnFlags_WidthFixed, 110.0f);
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 24.0f);
		ImGui::TableHeadersRow();
		for (size_t i = 0; i < definition_.parameters.size(); ++i) {
			AnimationParameter& parameter = definition_.parameters[i];
			ImGui::PushID(static_cast<int>(i));
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			InputString("##name", parameter.name, -FLT_MIN);
			if (ImGui::IsItemActivated()) {
				renameFrom_ = parameter.name;
			}
			if (ImGui::IsItemDeactivatedAfterEdit()) {
				RenameParameter(renameFrom_, parameter.name);
			}
			ImGui::TableNextColumn();
			int type = static_cast<int>(parameter.type);
			ImGui::SetNextItemWidth(-FLT_MIN);
			if (ImGui::Combo("##type", &type, kTypeLabels, IM_ARRAYSIZE(kTypeLabels))) {
				parameter.type = static_cast<AnimationParameterType>(type);
				parameter.value = 0.0f;
				// 条件の比べ方を、種類に合わせる
				for (AnimationTransition& transition : definition_.transitions) {
					for (AnimationCondition& condition : transition.conditions) {
						if (condition.parameter != parameter.name) {
							continue;
						}
						if (parameter.type == AnimationParameterType::kFloat) {
							condition.op = AnimationConditionOp::kGreater;
						} else {
							condition.op = AnimationConditionOp::kIsSet;
						}
					}
				}
			}
			ImGui::TableNextColumn();
			if (parameter.type == AnimationParameterType::kBool) {
				bool value = parameter.value != 0.0f;
				if (ImGui::Checkbox("##value", &value)) {
					parameter.value = value ? 1.0f : 0.0f;
				}
			} else if (parameter.type == AnimationParameterType::kFloat) {
				ImGui::SetNextItemWidth(-FLT_MIN);
				ImGui::DragFloat("##value", &parameter.value, 0.01f);
			} else {
				ImGui::TextDisabled("-");
			}
			ImGui::TableNextColumn();
			if (RemoveButton("この値を消す（使っている条件・キーは赤字になる）")) {
				removeIndex = static_cast<int>(i);
			}
			ImGui::PopID();
		}
		ImGui::EndTable();
	}
	if (removeIndex >= 0) {
		definition_.parameters.erase(definition_.parameters.begin() + removeIndex);
	}
	if (ImGui::Button("+ 値を足す")) {
		AnimationParameter parameter;
		parameter.name = UniqueName("Trigger", [&](const std::string& name) { return definition_.FindParameter(name) != nullptr; });
		definition_.parameters.push_back(parameter);
	}
}

void AnimationControllerEditor::DrawTransitions() {
	ImGui::TextDisabled("上から順に調べ、最初に条件がそろったものへ切り替える（「どの状態からでも」を先に調べる）");
	std::vector<std::string> fromNames = { kAnyState };
	std::vector<std::string> stateNames;
	for (const AnimationStateDefinition& state : definition_.states) {
		fromNames.push_back(state.name);
		stateNames.push_back(state.name);
	}
	std::vector<std::string> parameterNames;
	for (const AnimationParameter& parameter : definition_.parameters) {
		parameterNames.push_back(parameter.name);
	}

	int removeIndex = -1;
	int moveFrom = -1;
	int moveTo = -1;
	for (size_t i = 0; i < definition_.transitions.size(); ++i) {
		AnimationTransition& transition = definition_.transitions[i];
		ImGui::PushID(static_cast<int>(i));
		ImGui::Separator();
		// 元 → 先
		std::string from = transition.from;
		if (ComboString("##from", from, fromNames, 150.0f)) {
			transition.from = from;
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("元の状態（Any なら、どの状態からでも）");
		}
		ImGui::SameLine();
		ImGui::TextUnformatted("→");
		ImGui::SameLine();
		ComboString("##to", transition.to, stateNames, 150.0f);
		ImGui::SameLine();
		ImGui::BeginDisabled(i == 0);
		if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
			moveFrom = static_cast<int>(i);
			moveTo = static_cast<int>(i) - 1;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(i + 1 >= definition_.transitions.size());
		if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
			moveFrom = static_cast<int>(i);
			moveTo = static_cast<int>(i) + 1;
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (RemoveButton("この切り替えを消す")) {
			removeIndex = static_cast<int>(i);
		}

		ImGui::Indent();
		ImGui::SetNextItemWidth(120.0f);
		ImGui::DragFloat("切り替えにかける時間", &transition.fade, 0.01f, 0.0f, 5.0f, "%.2f 秒");
		bool useExitTime = transition.exitTime >= 0.0f;
		if (ImGui::Checkbox("今のアニメーションが進んでから", &useExitTime)) {
			transition.exitTime = useExitTime ? 1.0f : -1.0f;
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("exitTime: 今のアニメーションが、決めた割合（1.0 で最後）まで進んでから切り替える");
		}
		if (useExitTime) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(120.0f);
			ImGui::SliderFloat("##exitTime", &transition.exitTime, 0.0f, 1.0f, "%.2f まで");
		}

		// 条件（すべてそろったら切り替える）
		ImGui::TextDisabled(transition.conditions.empty() ? "条件なし" : "条件（すべてそろったとき）");
		int removeCondition = -1;
		for (size_t c = 0; c < transition.conditions.size(); ++c) {
			AnimationCondition& condition = transition.conditions[c];
			ImGui::PushID(static_cast<int>(c));
			if (ComboString("##param", condition.parameter, parameterNames, 150.0f)) {
				// 値を選び直したら、比べ方を種類に合わせる
				const AnimationParameter* parameter = definition_.FindParameter(condition.parameter);
				condition.op = parameter != nullptr && parameter->type == AnimationParameterType::kFloat ? AnimationConditionOp::kGreater : AnimationConditionOp::kIsSet;
			}
			const AnimationParameter* parameter = definition_.FindParameter(condition.parameter);
			ImGui::SameLine();
			if (parameter == nullptr || parameter->type == AnimationParameterType::kTrigger) {
				ImGui::TextDisabled("が引かれた");
			} else if (parameter->type == AnimationParameterType::kBool) {
				int index = condition.op == AnimationConditionOp::kIsFalse ? 1 : 0;
				ImGui::SetNextItemWidth(80.0f);
				if (ImGui::Combo("##bool", &index, kBoolOpLabels, IM_ARRAYSIZE(kBoolOpLabels))) {
					condition.op = index == 1 ? AnimationConditionOp::kIsFalse : AnimationConditionOp::kIsSet;
				}
			} else {
				int index = 0;
				for (int k = 0; k < IM_ARRAYSIZE(kFloatOps); ++k) {
					if (kFloatOps[k] == condition.op) {
						index = k;
					}
				}
				ImGui::SetNextItemWidth(60.0f);
				if (ImGui::Combo("##op", &index, kFloatOpLabels, IM_ARRAYSIZE(kFloatOpLabels))) {
					condition.op = kFloatOps[index];
				}
				if (condition.op == AnimationConditionOp::kIsSet || condition.op == AnimationConditionOp::kIsFalse) {
					condition.op = kFloatOps[index]; // 種類を数に変えたばかり
				}
				ImGui::SameLine();
				ImGui::SetNextItemWidth(80.0f);
				ImGui::DragFloat("##value", &condition.value, 0.01f);
			}
			ImGui::SameLine();
			if (RemoveButton("この条件を消す")) {
				removeCondition = static_cast<int>(c);
			}
			ImGui::PopID();
		}
		if (removeCondition >= 0) {
			transition.conditions.erase(transition.conditions.begin() + removeCondition);
		}
		if (ImGui::SmallButton("+ 条件")) {
			AnimationCondition condition;
			if (!definition_.parameters.empty()) {
				condition.parameter = definition_.parameters.front().name;
				if (definition_.parameters.front().type == AnimationParameterType::kFloat) {
					condition.op = AnimationConditionOp::kGreater;
				}
			}
			transition.conditions.push_back(condition);
		}
		ImGui::Unindent();
		ImGui::PopID();
	}
	if (moveFrom >= 0) {
		std::swap(definition_.transitions[static_cast<size_t>(moveFrom)], definition_.transitions[static_cast<size_t>(moveTo)]);
	}
	if (removeIndex >= 0) {
		definition_.transitions.erase(definition_.transitions.begin() + removeIndex);
	}
	ImGui::Separator();
	if (ImGui::Button("+ 切り替えを足す")) {
		AnimationTransition transition;
		transition.from = kAnyState;
		transition.to = definition_.states.empty() ? std::string() : definition_.states.front().name;
		transition.exitTime = 1.0f; // 条件を足すまで、すぐに切り替わり続けないように
		definition_.transitions.push_back(transition);
	}
}

void AnimationControllerEditor::DrawKeys() {
	ImGui::TextDisabled("キーを押すと、トリガーを引く。オン・オフ・数の値は、押している間だけ変わる（数は、決めた値になめらかに近づき、離すと最初の値に戻る）");
	ImGui::TextDisabled("（エディタでコードなしに試す用。入力欄に文字を打っている間は効かない）");
	std::vector<std::string> triggers; // 割り当てられる値（すべて）
	for (const AnimationParameter& parameter : definition_.parameters) {
		triggers.push_back(parameter.name);
	}
	CaptureKey();
	int removeIndex = -1;
	for (size_t i = 0; i < definition_.keys.size(); ++i) {
		AnimationKeyBinding& binding = definition_.keys[i];
		ImGui::PushID(static_cast<int>(i));
		// キー: ボタンを押してから、キーを押す（一覧からも選べる）
		const bool capturing = capturingKey_ == static_cast<int>(i);
		const std::string label = capturing ? std::string("キーを押す… (Esc でやめる)") : (binding.key.empty() ? std::string("（キーなし）") : binding.key);
		if (ImGui::Button((label + "###key").c_str(), ImVec2(190.0f, 0.0f))) {
			capturingKey_ = capturing ? -1 : static_cast<int>(i);
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("押してから、割り当てたいキーを押す");
		}
		ImGui::SameLine();
		if (ImGui::BeginCombo("##keyList", nullptr, ImGuiComboFlags_NoPreview)) {
			for (const KeyName& entry : kKeyNames) {
				if (ImGui::Selectable(entry.name, binding.key == entry.name)) {
					binding.key = entry.name;
					capturingKey_ = -1;
				}
			}
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("一覧から選ぶ");
		}
		ImGui::SameLine();
		ImGui::TextUnformatted("→");
		ImGui::SameLine();
		ComboString("##trigger", binding.trigger, triggers, 160.0f);
		const AnimationParameter* target = definition_.FindParameter(binding.trigger);
		if (target != nullptr && target->type == AnimationParameterType::kFloat) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(90.0f);
			ImGui::DragFloat("##value", &binding.value, 0.05f, 0.0f, 0.0f, "%.2f");
			if (ImGui::IsItemHovered()) {
				ImGui::SetTooltip("押している間の値（2 つ以上押していれば、大きいほう）");
			}
		} else if (target != nullptr && target->type == AnimationParameterType::kBool) {
			ImGui::SameLine();
			ImGui::TextDisabled("押している間オン");
		}
		ImGui::SameLine();
		if (RemoveButton("この割り当てを消す")) {
			removeIndex = static_cast<int>(i);
		}
		ImGui::PopID();
	}
	if (removeIndex >= 0) {
		definition_.keys.erase(definition_.keys.begin() + removeIndex);
		capturingKey_ = -1;
	}
	if (triggers.empty()) {
		ImGui::TextDisabled("（先に「値」のタブで、値を足してください）");
	}
	if (ImGui::Button("+ キーを足す")) {
		AnimationKeyBinding binding;
		binding.trigger = triggers.empty() ? std::string() : triggers.front();
		definition_.keys.push_back(binding);
		capturingKey_ = static_cast<int>(definition_.keys.size()) - 1; // すぐにキーを押せるように
	}
}

void AnimationControllerEditor::CaptureKey() {
	if (capturingKey_ < 0 || capturingKey_ >= static_cast<int>(definition_.keys.size())) {
		capturingKey_ = -1;
		return;
	}
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
		capturingKey_ = -1;
		return;
	}
	for (const KeyName& entry : kKeyNames) {
		if (entry.key != ImGuiKey_Escape && ImGui::IsKeyPressed(entry.key, false)) {
			definition_.keys[static_cast<size_t>(capturingKey_)].key = entry.name;
			capturingKey_ = -1;
			return;
		}
	}
}

void AnimationControllerEditor::DrawConfirmPopup() {
	if (confirmRequested_) {
		ImGui::OpenPopup("保存していない変更###ControllerConfirm");
		confirmRequested_ = false;
	}
	if (ImGui::BeginPopupModal("保存していない変更###ControllerConfirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::Text("%s に、保存していない変更があります。", AssetCatalog::FileNameOf(path_).c_str());
		ImGui::Text("%s を開く前に、どうしますか？", AssetCatalog::FileNameOf(pendingPath_).c_str());
		auto openPending = [this]() {
			if (LoadFile(pendingPath_)) {
				previewModel_ = pendingPreviewModel_;
			}
			pendingPath_.clear();
			ImGui::CloseCurrentPopup();
		};
		if (ImGui::Button("保存して開く")) {
			if (Save()) {
				openPending();
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("保存せずに開く")) {
			openPending();
		}
		ImGui::SameLine();
		if (ImGui::Button("やめる")) {
			pendingPath_.clear();
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void AnimationControllerEditor::DrawResetPopup() {
	if (resetRequested_) {
		ImGui::OpenPopup("リセット###ControllerReset");
		resetRequested_ = false;
	}
	if (ImGui::BeginPopupModal("リセット###ControllerReset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::Text("保存していない変更を捨てて、最後に保存した状態に戻しますか？");
		if (ImGui::Button("リセットする")) {
			Reset();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("やめる")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

#endif

} // namespace Engine
