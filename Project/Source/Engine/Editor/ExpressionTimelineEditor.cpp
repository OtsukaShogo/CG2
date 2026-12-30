#include "ExpressionTimelineEditor.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "Core/DebugUtil.h"
#include "Editor/AssetCatalog.h"
#ifdef USE_IMGUI
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする
#include "Editor/InspectorFields.h"
#include "Scene/PlacedModel.h"
#include "Scene/ScenePlacement.h"
#endif

namespace Engine {

namespace {

	// UTF-8 の文字列から、ファイルのパスを作る
	std::filesystem::path ToFsPath(const std::string& utf8) {
		return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size()));
	}

	// ファイルの .face.json を読む（なければ、空で false）
	bool ReadTimelineFile(const std::string& path, ExpressionTimeline& out) {
		out = ExpressionTimeline{};
		std::ifstream file(ToFsPath(path), std::ios::binary);
		if (!file.is_open()) {
			return false;
		}
		std::ostringstream stream;
		stream << file.rdbuf();
		std::string error;
		return ParseExpressionTimeline(stream.str(), out, error);
	}

} // namespace

// ---- ファイル（どのビルドでも） ----

void ExpressionTimelineEditor::Open(const std::string& modelPath, const std::string& previewModel, const std::string& file,
	const std::string& clip, bool selectAnimation) {
	open_ = true;
	focusRequested_ = true;
	if (modelPath != modelPath_ && HasUnsavedChanges()) {
		confirmRequested_ = true; // 別のモデル: 保存していない変更をどうするか聞く
		pendingModelPath_ = modelPath;
		pendingFile_ = file;
		pendingClip_ = clip;
		pendingSelectAnimation_ = selectAnimation;
		previewModel_ = previewModel;
		return;
	}
	if (modelPath != modelPath_) {
		(void)Load(modelPath);
	}
	if (!previewModel.empty()) {
		previewModel_ = previewModel;
	}
	if (selectAnimation) {
		animationFile_ = file;
		animationClip_ = clip;
		time_ = 0.0f;
		playing_ = false;
		selectedTrack_.clear();
		selectedKey_ = -1;
	}
}

bool ExpressionTimelineEditor::Load(const std::string& modelPath) {
	if (!modelPath_.empty()) {
		ClearEditingExpressionTimeline(modelPath_); // 前のモデルは、ファイルの内容に戻す
	}
	modelPath_ = modelPath;
	timelinePath_ = modelPath.empty() ? std::string() : ExpressionTimelinePathFor(modelPath);
	ClearEditingExpressionTimeline(modelPath_);
	timeline_ = modelPath_.empty() ? ExpressionTimeline{} : GetExpressionTimeline(modelPath_);
	saved_ = WriteExpressionTimeline(timeline_);
	committed_ = saved_;
	undoSteps_.clear();
	redoSteps_.clear();
	revision_ = GetExpressionTimelineRevision(timelinePath_);
	selectedTrack_.clear();
	selectedKey_ = -1;
	return true;
}

bool ExpressionTimelineEditor::Save() {
	if (timelinePath_.empty()) {
		return false;
	}
	CommitChanges();
	std::string error;
	if (!SaveExpressionTimeline(timelinePath_, timeline_, error)) {
		DebugUtil::Log("[ExpressionTimeline] " + error + "\n");
		return false;
	}
	saved_ = WriteExpressionTimeline(timeline_);
	revision_ = GetExpressionTimelineRevision(timelinePath_);
	ClearEditingExpressionTimeline(modelPath_); // 保存した内容（ファイル）を使う
	DebugUtil::Log("[ExpressionTimeline] 保存しました: " + timelinePath_ + "\n");
	return true;
}

void ExpressionTimelineEditor::Reset() {
	if (modelPath_.empty()) {
		return;
	}
	CommitChanges(); // 今の変更を記録してから（Ctrl+Z で、リセットの前に戻せるように）
	ApplyText(saved_);
	CommitChanges();
	ClearEditingExpressionTimeline(modelPath_);
}

bool ExpressionTimelineEditor::HasUnsavedChanges() const {
	return !modelPath_.empty() && WriteExpressionTimeline(timeline_) != saved_;
}

void ExpressionTimelineEditor::ApplyEditing() {
	if (modelPath_.empty()) {
		return;
	}
	if (HasUnsavedChanges()) {
		SetEditingExpressionTimeline(modelPath_, timeline_);
	} else {
		ClearEditingExpressionTimeline(modelPath_);
	}
}

ExpressionClip& ExpressionTimelineEditor::CurrentClip() {
	return timeline_.animations[animationKey_];
}

void ExpressionTimelineEditor::CommitChanges() {
	const std::string current = WriteExpressionTimeline(timeline_);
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

void ExpressionTimelineEditor::ApplyText(const std::string& text) {
	std::string error;
	ExpressionTimeline timeline;
	if (ParseExpressionTimeline(text, timeline, error)) {
		timeline_ = timeline;
	}
	committed_ = WriteExpressionTimeline(timeline_);
	selectedTrack_.clear();
	selectedKey_ = -1;
	draggingKey_ = false;
}

void ExpressionTimelineEditor::Undo() {
	CommitChanges(); // 記録していない変更があれば、先に記録する
	if (undoSteps_.empty()) {
		return;
	}
	redoSteps_.push_back(committed_);
	const std::string text = undoSteps_.back();
	undoSteps_.pop_back();
	ApplyText(text);
}

void ExpressionTimelineEditor::Redo() {
	if (redoSteps_.empty()) {
		return;
	}
	undoSteps_.push_back(committed_);
	const std::string text = redoSteps_.back();
	redoSteps_.pop_back();
	ApplyText(text);
}

bool ExpressionTimelineEditor::CopyFrom(const std::string& sourcePath, const std::string& animationKey) {
	ExpressionTimeline source;
	if (!ReadTimelineFile(sourcePath, source)) {
		return false;
	}
	bool copied = false;
	for (const auto& [key, clip] : source.animations) {
		if ((animationKey.empty() || key == animationKey) && !clip.IsEmpty()) {
			timeline_.animations[key] = clip;
			copied = true;
		}
	}
	return copied;
}

// ---- 画面 ----

#ifdef USE_IMGUI

namespace {

	constexpr float kLabelWidth = 120.0f; // 表情の名前の列の幅
	constexpr float kRowHeight = 20.0f;
	constexpr float kRulerHeight = 22.0f;
	constexpr float kKeyRadius = 5.5f;
	constexpr float kTimeSnap = 0.01f;    // キーの時間は、0.01 秒ごと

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

	float SnapTime(float time) {
		return std::round(time / kTimeSnap) * kTimeSnap;
	}

	ImU32 Color(const ImVec4& color, float alpha = 1.0f) {
		return ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, color.w * alpha));
	}

	// キー（ひし形）を描く
	void DrawKeyShape(ImDrawList* drawList, ImVec2 center, ImU32 fill, ImU32 border, ExpressionInterpolation interpolation) {
		const float r = kKeyRadius;
		if (interpolation == ExpressionInterpolation::kStep) {
			// パッと: 四角
			drawList->AddRectFilled(ImVec2(center.x - r * 0.8f, center.y - r * 0.8f), ImVec2(center.x + r * 0.8f, center.y + r * 0.8f), fill);
			drawList->AddRect(ImVec2(center.x - r * 0.8f, center.y - r * 0.8f), ImVec2(center.x + r * 0.8f, center.y + r * 0.8f), border);
			return;
		}
		const ImVec2 points[4] = { ImVec2(center.x, center.y - r), ImVec2(center.x + r, center.y), ImVec2(center.x, center.y + r), ImVec2(center.x - r, center.y) };
		drawList->AddConvexPolyFilled(points, 4, fill);
		drawList->AddPolyline(points, 4, border, ImDrawFlags_Closed, 1.0f);
	}

} // namespace

PlacedModel* ExpressionTimelineEditor::FindPreviewModel(ScenePlacement* placement) const {
	if (placement == nullptr || modelPath_.empty()) {
		return nullptr;
	}
	PlacedModel* sameModel = nullptr;
	for (PlacedObject* object : placement->GetObjects()) {
		PlacedModel* model = dynamic_cast<PlacedModel*>(object);
		if (model == nullptr || model->GetModelPath() != modelPath_ || !model->HasSkeleton()) {
			continue;
		}
		if (!previewModel_.empty() && model->GetName() == previewModel_) {
			return model;
		}
		if (sameModel == nullptr) {
			sameModel = model;
		}
	}
	return sameModel;
}

std::vector<std::string> ExpressionTimelineEditor::ModelExpressionNames() const {
	std::vector<std::string> names = frameModel_ != nullptr ? frameModel_->GetModelExpressionNames() : std::vector<std::string>();
	if (names.empty()) {
		for (const char* name : PlacedModel::kExpressionNames) {
			names.emplace_back(name);
		}
	}
	return names;
}

std::vector<std::string> ExpressionTimelineEditor::RowNames() const {
	// 使っている表情（キーのあるもの・足したばかりのもの）
	std::vector<std::string> used;
	if (const auto found = timeline_.animations.find(animationKey_); found != timeline_.animations.end()) {
		for (const ExpressionTrack& track : found->second.tracks) {
			if (!track.keys.empty()) {
				used.push_back(track.expression);
			}
		}
	}
	if (const auto added = addedRows_.find(animationKey_); added != addedRows_.end()) {
		used.insert(used.end(), added->second.begin(), added->second.end());
	}
	// モデルの表情の順に並べる（モデルにない表情（ほかのモデルから写したものなど）は、後ろに）
	std::vector<std::string> rows;
	for (const std::string& name : ModelExpressionNames()) {
		if (std::find(used.begin(), used.end(), name) != used.end()) {
			rows.push_back(name);
		}
	}
	for (const std::string& name : used) {
		if (std::find(rows.begin(), rows.end(), name) == rows.end()) {
			rows.push_back(name);
		}
	}
	return rows;
}

void ExpressionTimelineEditor::AddRow(const std::string& expression) {
	std::vector<std::string>& added = addedRows_[animationKey_];
	if (std::find(added.begin(), added.end(), expression) == added.end()) {
		added.push_back(expression);
	}
}

void ExpressionTimelineEditor::RemoveRow(const std::string& expression) {
	if (const auto added = addedRows_.find(animationKey_); added != addedRows_.end()) {
		added->second.erase(std::remove(added->second.begin(), added->second.end(), expression), added->second.end());
	}
	if (ExpressionTrack* track = CurrentClip().FindTrack(expression)) {
		track->keys.clear(); // 元に戻す（Ctrl+Z）で、キーごと戻せる
	}
	if (selectedTrack_ == expression) {
		selectedTrack_.clear();
		selectedKey_ = -1;
	}
}

void ExpressionTimelineEditor::Draw(ScenePlacement* placement) {
	// 外でファイルを書き換えたら、保存していない変更がなければ読み直す
	// （自分で保存したときも、ファイルの見張りから知らせが来る。中身が同じなら、選んでいるキー・元に戻す履歴はそのまま）
	if (!timelinePath_.empty() && GetExpressionTimelineRevision(timelinePath_) != revision_) {
		ExpressionTimeline onDisk;
		(void)ReadTimelineFile(timelinePath_, onDisk); // ファイルがなければ、空
		if (!HasUnsavedChanges() && WriteExpressionTimeline(onDisk) != saved_) {
			const std::string keepFile = animationFile_;
			const std::string keepClip = animationClip_;
			(void)Load(modelPath_);
			animationFile_ = keepFile;
			animationClip_ = keepClip;
		}
		revision_ = GetExpressionTimelineRevision(timelinePath_);
	}
	ApplyEditing();
	if (!open_) {
		focused_ = false;
		return;
	}
	if (focusRequested_) {
		ImGui::SetNextWindowFocus();
		focusRequested_ = false;
	}
	// 確かめるモデル（置いた物は消えることがあるので、毎フレーム探し直す）
	frameModel_ = FindPreviewModel(placement);
	bool visible = false;
	ImGui::SetNextWindowSize(ImVec2(760.0f, 420.0f), ImGuiCond_FirstUseEver);
	if (ImGui::Begin(kWindowName, &open_)) {
		visible = true;
		focused_ = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
		if (modelPath_.empty()) {
			ImGui::TextWrapped("置いたモデル（VRM など）の詳細パネルの「表情のタイムライン」から開きます。"
				"アニメーションの決まった時間に、表情を変えられます（モデルのファイルごと。同じモデルを置いたものは、同じ表情）。");
		} else {
			DrawToolbar(placement);
			ImGui::Separator();
			DrawAnimationSelector();
			const float duration = frameModel_ != nullptr ? frameModel_->GetAnimationDuration(animationFile_, animationClip_) : 0.0f;
			// タイムラインの長さ: アニメーションの長さ（分からないとき（モデルを置いていない・見つからない）も、
			// 今あるキーを、0 秒や短い長さに押し込めないようにする）
			const float length = (std::max)({ duration, LastKeyTime(), duration > 0.0f ? 0.0f : 2.0f, 0.1f });
			if (animationKey_.empty()) {
				ImGui::TextDisabled(frameModel_ == nullptr
					? "（このモデルを、今のシーンに置くと、アニメーションを選んで確かめられます）"
					: "（アニメーションが見つかりません。ファイルと名前を確かめてください）");
			} else {
				if (duration <= 0.0f && frameModel_ != nullptr) {
					ImGui::TextDisabled("（このアニメーションが、モデルで見つかりません。キーの時間は、そのまま残します）");
				} else if (frameModel_ == nullptr) {
					ImGui::TextDisabled("（このモデルを、今のシーンに置くと、アニメーションの長さが分かり、姿勢と表情を確かめられます）");
				}
				DrawTransport(length);
				DrawTimeline(length);
				DrawSelectedKey(length);
			}
		}
		// Delete: 選んでいるキーを消す
		if (focused_ && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete, false) && !selectedTrack_.empty()) {
			if (ExpressionTrack* track = CurrentClip().FindTrack(selectedTrack_);
				track != nullptr && selectedKey_ >= 0 && selectedKey_ < static_cast<int>(track->keys.size())) {
				track->keys.erase(track->keys.begin() + selectedKey_);
				selectedTrack_.clear();
				selectedKey_ = -1;
			}
		}
	} else {
		focused_ = false;
	}
	ImGui::End();
	DrawCopyPopup();
	DrawConfirmPopup();
	DrawResetPopup();

	// 再生と、ビューポートのモデルで確かめる
	if (open_ && playing_ && frameModel_ != nullptr && !animationKey_.empty()) {
		const float duration = frameModel_->GetAnimationDuration(animationFile_, animationClip_);
		time_ += ImGui::GetIO().DeltaTime;
		if (time_ > duration) {
			if (loop_ && duration > 0.0f) {
				time_ = std::fmod(time_, duration);
			} else {
				time_ = duration;
				playing_ = false;
			}
		}
	}
	// 開いている間は、ビューポートのモデルを、この時間の姿勢と表情にする
	if (open_ && visible && frameModel_ != nullptr && !animationKey_.empty()) {
		frameModel_->PreviewAnimation(animationFile_, animationClip_, time_);
	}

	// 項目を離したら、そこまでの変更を 1つの操作として記録する
	if (!ImGui::IsAnyItemActive() && !draggingKey_) {
		CommitChanges();
	}
}

void ExpressionTimelineEditor::DrawToolbar(ScenePlacement* placement) {
	ImGui::Text("モデル: %s", AssetCatalog::FileNameOf(modelPath_).c_str());
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("%s\n保存先: %s", modelPath_.c_str(), timelinePath_.c_str());
	}
	ImGui::SameLine();
	// 確かめに使う、置いたモデル（同じモデルを 2 つ以上置いているとき）
	std::vector<std::string> models;
	if (placement != nullptr) {
		for (PlacedObject* object : placement->GetObjects()) {
			if (PlacedModel* model = dynamic_cast<PlacedModel*>(object); model != nullptr && model->GetModelPath() == modelPath_) {
				models.push_back(model->GetName());
			}
		}
	}
	if (models.size() > 1) {
		std::string current = frameModel_ != nullptr ? frameModel_->GetName() : previewModel_;
		if (ComboString("確かめるもの", current, models, 140.0f)) {
			previewModel_ = current;
		}
		ImGui::SameLine();
	}
	ImGui::BeginDisabled(!HasUnsavedChanges());
	if (ImGui::Button("保存")) {
		(void)Save();
	}
	ImGui::SameLine();
	if (ImGui::Button("リセット")) {
		resetRequested_ = true;
	}
	ImGui::EndDisabled();
	if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
		ImGui::SetTooltip("最後に保存した状態に戻す（Ctrl+Z で、リセットの前に戻せる）");
	}
	ImGui::SameLine();
	if (ImGui::Button("ほかのモデルからコピー")) {
		// Resource の中の .face.json を探す（このモデルのものは除く）
		copySources_.clear();
		std::error_code ec;
		for (auto it = std::filesystem::recursive_directory_iterator("Resource", ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
			if (!it->is_regular_file(ec)) {
				continue;
			}
			const std::u8string u8 = it->path().generic_u8string();
			const std::string path(reinterpret_cast<const char*>(u8.data()), u8.size());
			if (path.size() > 10 && path.compare(path.size() - 10, 10, ".face.json") == 0 && path != timelinePath_) {
				copySources_.push_back(path);
			}
		}
		std::sort(copySources_.begin(), copySources_.end());
		copySource_ = copySources_.empty() ? std::string() : copySources_.front();
		copyMessage_.clear();
		copyRequested_ = true;
	}
	if (HasUnsavedChanges()) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f), "(未保存)");
	}
}

void ExpressionTimelineEditor::DrawAnimationSelector() {
	InspectorFields fields(InspectorFields::Mode::kDraw);
	const std::string beforeFile = animationFile_;
	ImGui::PushItemWidth(240.0f);
	fields.Asset("ファイル##animationFile", animationFile_, AssetKind::kAnimation);
	ImGui::PopItemWidth();
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("アニメーションのファイル（コンテンツブラウザからドラッグ。空なら、モデルのファイルに入っているもの）");
	}
	if (animationFile_ != beforeFile) {
		animationClip_.clear();
	}
	ImGui::SameLine();
	const std::vector<std::string> clips = frameModel_ != nullptr ? frameModel_->GetAnimationNames(animationFile_) : std::vector<std::string>();
	if (ComboString("アニメーション##animationClip", animationClip_, clips, 200.0f, "（最初のもの）")) {
		time_ = 0.0f;
	}
	// 表情を付けたアニメーションの一覧（選ぶと、そのアニメーションへ）
	ImGui::SameLine();
	ImGui::SetNextItemWidth(170.0f);
	size_t withExpressions = 0;
	for (const auto& [key, clip] : timeline_.animations) {
		withExpressions += clip.IsEmpty() ? 0 : 1;
	}
	const std::string listLabel = "表情を付けたもの (" + std::to_string(withExpressions) + ")";
	if (ImGui::BeginCombo("##withExpressions", listLabel.c_str())) {
		for (const auto& [key, clip] : timeline_.animations) {
			if (clip.IsEmpty()) {
				continue;
			}
			if (ImGui::Selectable(key.c_str(), key == animationKey_)) {
				SplitExpressionAnimationKey(key, animationFile_, animationClip_);
				time_ = 0.0f;
			}
		}
		ImGui::EndCombo();
	}
	// 今のアニメーションの名前（確かめるモデルで、"最初のもの" を本当の名前にする）
	if (frameModel_ != nullptr) {
		animationKey_ = frameModel_->GetAnimationKey(animationFile_, animationClip_);
	} else {
		animationKey_ = animationClip_.empty() && animationFile_.empty() ? std::string() : ExpressionAnimationKey(animationFile_, animationClip_);
	}
}

float ExpressionTimelineEditor::LastKeyTime() const {
	float last = 0.0f;
	if (const auto found = timeline_.animations.find(animationKey_); found != timeline_.animations.end()) {
		for (const ExpressionTrack& track : found->second.tracks) {
			for (const ExpressionKey& key : track.keys) {
				last = (std::max)(last, key.time);
			}
		}
	}
	return last;
}

void ExpressionTimelineEditor::DrawTransport(float duration) {
	if (ImGui::Button(playing_ ? "■ 停止" : "▶ 再生")) {
		playing_ = !playing_;
		if (playing_ && duration > 0.0f && time_ >= duration) {
			time_ = 0.0f;
		}
	}
	ImGui::SameLine();
	ImGui::Text("%.2f / %.2f 秒", static_cast<double>(time_), static_cast<double>(duration));
	ImGui::SameLine();
	ImGui::Checkbox("ループ", &loop_);
	ImGui::SameLine();
	ImGui::TextDisabled("(?)");
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip(
			"このウィンドウを開いている間、置いたモデルは、この時間の姿勢と表情になる（ゲームの動きは止まる）\n"
			"目盛り・行の何もないところ: クリック・ドラッグで時間（赤い線）を動かす\n"
			"「+ 表情を足す」: 使う表情の行を足す / 行の x: その表情のキーをすべて消す\n"
			"表情の行をダブルクリック / 行の名前の + : キーを足す\n"
			"キーをドラッグ: 時間を変える（0.01 秒ごと）\n"
			"キーを右クリック: つなぎ方（なめらか・まっすぐ・パッと）・消す\n"
			"Delete: 選んだキーを消す / Ctrl+Z・Ctrl+Y: 元に戻す・やり直す\n"
			"ひし形: なめらか・まっすぐ / 四角: パッと（次のキーまで同じ強さ）\n"
			"キーのない表情は、詳細パネルの値のまま");
	}
	time_ = std::clamp(time_, 0.0f, (std::max)(duration, 0.0f));
}

void ExpressionTimelineEditor::DrawTimeline(float duration) {
	const std::vector<std::string> rows = RowNames();
	const ImVec4 accent = ImGui::GetStyleColorVec4(ImGuiCol_CheckMark);
	const ImVec4 text = ImGui::GetStyleColorVec4(ImGuiCol_Text);
	const ImVec4 frame = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
	const float length = (std::max)(duration, 0.1f);

	// 行が多いときは、この中だけスクロールする（少ないときも、時間を動かせるように 3 行分の高さは取る）
	constexpr size_t kMinRows = 3;
	const size_t slots = (std::max)(rows.size(), kMinRows);
	const float height = (std::min)(kRulerHeight + kRowHeight * static_cast<float>(slots) + 4.0f, (std::max)(ImGui::GetContentRegionAvail().y - 70.0f, 120.0f));
	if (!ImGui::BeginChild("##timeline", ImVec2(0.0f, height), ImGuiChildFlags_Borders)) {
		ImGui::EndChild();
		return;
	}
	ImDrawList* drawList = ImGui::GetWindowDrawList();
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	const float width = (std::max)(ImGui::GetContentRegionAvail().x, kLabelWidth + 60.0f);
	const float trackLeft = origin.x + kLabelWidth;
	const float trackWidth = width - kLabelWidth - 8.0f;
	auto timeToX = [&](float t) { return trackLeft + t / length * trackWidth; };
	auto xToTime = [&](float x) { return std::clamp((x - trackLeft) / trackWidth * length, 0.0f, length); };
	const ImVec2 mouse = ImGui::GetMousePos();

	// ---- 目盛り（クリック・ドラッグで時間を動かす） ----
	ImGui::SetCursorScreenPos(ImVec2(trackLeft, origin.y));
	ImGui::InvisibleButton("##ruler", ImVec2(trackWidth, kRulerHeight));
	if (ImGui::IsItemActivated()) {
		scrubbing_ = true;
		playing_ = false;
	}
	if (scrubbing_) {
		if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
			time_ = xToTime(mouse.x);
		} else {
			scrubbing_ = false;
		}
	}
	drawList->AddRectFilled(ImVec2(trackLeft, origin.y), ImVec2(trackLeft + trackWidth, origin.y + kRulerHeight), Color(frame));

	// 目盛りの左: 使う表情を足す
	ImGui::SetCursorScreenPos(ImVec2(origin.x + 4.0f, origin.y + 1.0f));
	if (ImGui::SmallButton("+ 表情を足す")) {
		ImGui::OpenPopup("##addExpression");
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("このアニメーションで使う表情の行を足す");
	}
	if (ImGui::BeginPopup("##addExpression")) {
		bool any = false;
		for (const std::string& name : ModelExpressionNames()) {
			if (std::find(rows.begin(), rows.end(), name) != rows.end()) {
				continue;
			}
			any = true;
			if (ImGui::Selectable(name.c_str())) {
				AddRow(name);
			}
		}
		if (!any) {
			ImGui::TextDisabled("（すべての表情を使っています）");
		}
		ImGui::EndPopup();
	}
	const float step = length <= 2.0f ? 0.1f : (length <= 6.0f ? 0.25f : 0.5f); // 目盛りの間隔
	const int labelEvery = length <= 2.0f ? 5 : (length <= 6.0f ? 4 : 2);       // 何本ごとに数字を出すか
	for (int i = 0; static_cast<float>(i) * step <= length + 1e-4f; ++i) {
		const float t = static_cast<float>(i) * step;
		const float x = timeToX(t);
		const bool major = i % labelEvery == 0;
		drawList->AddLine(ImVec2(x, origin.y + (major ? 8.0f : 15.0f)), ImVec2(x, origin.y + kRulerHeight), Color(text, major ? 0.6f : 0.3f));
		if (major) {
			char label[16];
			std::snprintf(label, sizeof(label), "%.1f", static_cast<double>(t));
			drawList->AddText(ImVec2(x + 2.0f, origin.y), Color(text, 0.7f), label);
		}
	}

	// ---- 表情の行 ----
	const float rowsTop = origin.y + kRulerHeight;
	ExpressionClip& clip = CurrentClip();
	for (size_t r = 0; r < rows.size(); ++r) {
		const float y = rowsTop + kRowHeight * static_cast<float>(r);
		const std::string& name = rows[r];
		const ExpressionTrack* track = clip.FindTrack(name);
		const bool hasKeys = track != nullptr && !track->keys.empty();
		if (r % 2 == 1) {
			drawList->AddRectFilled(ImVec2(origin.x, y), ImVec2(origin.x + width, y + kRowHeight), Color(frame, 0.35f));
		}
		// 名前と「+」（今の時間にキーを足す）
		ImGui::SetCursorScreenPos(ImVec2(origin.x + 4.0f, y + 2.0f));
		ImGui::PushID(name.c_str());
		if (ImGui::SmallButton("+")) {
			ExpressionTrack& target = clip.GetOrAddTrack(name);
			const float weight = target.keys.empty() ? 1.0f : target.Evaluate(time_);
			target.keys.push_back({ SnapTime(time_), weight, ExpressionInterpolation::kSmooth });
			target.SortKeys();
			selectedTrack_ = name;
			for (size_t k = 0; k < target.keys.size(); ++k) {
				if (std::fabs(target.keys[k].time - SnapTime(time_)) < 1e-5f) {
					selectedKey_ = static_cast<int>(k);
				}
			}
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("今の時間（%.2f 秒）に、キーを足す", static_cast<double>(time_));
		}
		ImGui::SameLine();
		ImGui::TextColored(hasKeys ? text : ImVec4(text.x, text.y, text.z, 0.55f), "%s", name.c_str());
		// 「x」: この表情の行を消す（キーもすべて消す）
		ImGui::SetCursorScreenPos(ImVec2(origin.x + kLabelWidth - 22.0f, y + 2.0f));
		bool removeRow = false;
		if (ImGui::SmallButton("x")) {
			removeRow = true;
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("この表情の行を消す（このアニメーションの、%s のキーをすべて消す。Ctrl+Z で戻せる）", name.c_str());
		}
		ImGui::PopID();
		if (removeRow) {
			RemoveRow(name);
			continue;
		}
		if (hasKeys) {
			// 強さの線（キーの間のつなぎ方が分かるように）
			const float top = y + 3.0f;
			const float bottom = y + kRowHeight - 3.0f;
			constexpr int kSegments = 120;
			ImVec2 previousPoint;
			for (int s = 0; s <= kSegments; ++s) {
				const float t = length * static_cast<float>(s) / kSegments;
				const ImVec2 point(timeToX(t), bottom + (top - bottom) * track->Evaluate(t));
				if (s > 0) {
					drawList->AddLine(previousPoint, point, Color(accent, 0.45f), 1.5f);
				}
				previousPoint = point;
			}
		}
	}

	if (rows.empty()) {
		drawList->AddText(ImVec2(trackLeft + 8.0f, rowsTop + 4.0f), Color(text, 0.55f), "左上の「+ 表情を足す」で、使う表情を選びます");
	}

	// ---- キーの操作（行の全体をボタンにする。何もないところは、クリック・ドラッグで時間を動かす） ----
	const float areaHeight = kRowHeight * static_cast<float>(slots);
	ImGui::SetCursorScreenPos(ImVec2(trackLeft - kKeyRadius, rowsTop));
	ImGui::InvisibleButton("##rows", ImVec2(trackWidth + kKeyRadius * 2.0f, areaHeight),
		ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
	const bool rowsHovered = ImGui::IsItemHovered();
	// マウスの下のキー
	std::string hoverTrack;
	int hoverKey = -1;
	int hoverRow = -1;
	if (rowsHovered) {
		hoverRow = static_cast<int>((mouse.y - rowsTop) / kRowHeight);
		if (hoverRow >= 0 && hoverRow < static_cast<int>(rows.size())) {
			if (const ExpressionTrack* track = clip.FindTrack(rows[static_cast<size_t>(hoverRow)])) {
				const float centerY = rowsTop + kRowHeight * (static_cast<float>(hoverRow) + 0.5f);
				float best = kKeyRadius + 2.0f;
				for (size_t k = 0; k < track->keys.size(); ++k) {
					const float d = std::fabs(timeToX(track->keys[k].time) - mouse.x);
					if (d <= best && std::fabs(mouse.y - centerY) <= kKeyRadius + 3.0f) {
						best = d;
						hoverTrack = track->expression;
						hoverKey = static_cast<int>(k);
					}
				}
			}
		} else {
			hoverRow = -1;
		}
	}
	if (rowsHovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hoverKey < 0 && hoverRow >= 0) {
		// ダブルクリック: キーを足す（強さは、その時間の強さ。キーがまだなければ 1）
		const std::string& name = rows[static_cast<size_t>(hoverRow)];
		ExpressionTrack& target = clip.GetOrAddTrack(name);
		const float t = SnapTime(xToTime(mouse.x));
		const float weight = target.keys.empty() ? 1.0f : target.Evaluate(t);
		target.keys.push_back({ t, weight, ExpressionInterpolation::kSmooth });
		target.SortKeys();
		selectedTrack_ = name;
		for (size_t k = 0; k < target.keys.size(); ++k) {
			if (std::fabs(target.keys[k].time - t) < 1e-5f) {
				selectedKey_ = static_cast<int>(k);
			}
		}
		draggingKey_ = false;
	} else if (rowsHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
		if (hoverKey >= 0) {
			// キーを選んで、ドラッグで時間を変えられるようにする
			selectedTrack_ = hoverTrack;
			selectedKey_ = hoverKey;
			draggingKey_ = true;
			dragStartMouseX_ = mouse.x;
			dragStartTime_ = clip.FindTrack(hoverTrack)->keys[static_cast<size_t>(hoverKey)].time;
		} else {
			// 何もないところ: 選択を外して、時間をそこへ（押している間は、ドラッグで動かす）
			selectedTrack_.clear();
			selectedKey_ = -1;
			time_ = xToTime(mouse.x);
			playing_ = false;
			scrubbing_ = true;
		}
	}
	if (rowsHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && hoverKey >= 0) {
		selectedTrack_ = hoverTrack;
		selectedKey_ = hoverKey;
		contextTrack_ = hoverTrack;
		contextKey_ = hoverKey;
		ImGui::OpenPopup("##keyMenu");
	}
	if (draggingKey_) {
		ExpressionTrack* track = clip.FindTrack(selectedTrack_);
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || track == nullptr || selectedKey_ < 0 || selectedKey_ >= static_cast<int>(track->keys.size())) {
			draggingKey_ = false;
		} else if (std::fabs(mouse.x - dragStartMouseX_) > 2.0f) {
			// 動かした時間（ほかのキーを追い越したら、並び直して、選んでいるキーを追いかける）
			const float t = std::clamp(SnapTime(dragStartTime_ + (mouse.x - dragStartMouseX_) / trackWidth * length), 0.0f, length);
			ExpressionKey moved = track->keys[static_cast<size_t>(selectedKey_)];
			moved.time = t;
			track->keys.erase(track->keys.begin() + selectedKey_);
			const auto at = std::upper_bound(track->keys.begin(), track->keys.end(), t, [](float value, const ExpressionKey& key) { return value < key.time; });
			selectedKey_ = static_cast<int>(at - track->keys.begin());
			track->keys.insert(at, moved);
			time_ = t; // 動かしている時間の表情を確かめる
			playing_ = false;
		}
	}

	// キーを描く
	for (size_t r = 0; r < rows.size(); ++r) {
		const ExpressionTrack* track = clip.FindTrack(rows[r]);
		if (track == nullptr) {
			continue;
		}
		const float centerY = rowsTop + kRowHeight * (static_cast<float>(r) + 0.5f);
		for (size_t k = 0; k < track->keys.size(); ++k) {
			const bool selected = track->expression == selectedTrack_ && static_cast<int>(k) == selectedKey_;
			const bool hovered = track->expression == hoverTrack && static_cast<int>(k) == hoverKey;
			const ExpressionKey& key = track->keys[k];
			// 強さが大きいほど、濃く塗る
			const ImU32 fill = selected ? Color(ImVec4(1.0f, 0.85f, 0.35f, 1.0f)) : Color(accent, 0.35f + 0.65f * key.weight);
			DrawKeyShape(drawList, ImVec2(timeToX(key.time), centerY), fill, Color(hovered || selected ? text : ImVec4(0, 0, 0, 1), 0.9f), key.interpolation);
		}
	}
	if (hoverKey >= 0 && !draggingKey_) {
		const ExpressionKey& key = clip.FindTrack(hoverTrack)->keys[static_cast<size_t>(hoverKey)];
		ImGui::SetTooltip("%s  %.2f 秒  強さ %.2f（%s）", hoverTrack.c_str(), static_cast<double>(key.time), static_cast<double>(key.weight),
			ExpressionInterpolationLabel(key.interpolation));
	}

	// 今の時間の線
	const float cursorX = timeToX(std::clamp(time_, 0.0f, length));
	drawList->AddLine(ImVec2(cursorX, origin.y), ImVec2(cursorX, rowsTop + areaHeight), Color(ImVec4(1.0f, 0.45f, 0.4f, 1.0f)), 1.5f);
	drawList->AddTriangleFilled(ImVec2(cursorX - 5.0f, origin.y), ImVec2(cursorX + 5.0f, origin.y), ImVec2(cursorX, origin.y + 7.0f), Color(ImVec4(1.0f, 0.45f, 0.4f, 1.0f)));

	// 右クリックのメニュー
	if (ImGui::BeginPopup("##keyMenu")) {
		ExpressionTrack* track = clip.FindTrack(contextTrack_);
		if (track == nullptr || contextKey_ < 0 || contextKey_ >= static_cast<int>(track->keys.size())) {
			ImGui::CloseCurrentPopup();
		} else {
			ExpressionKey& key = track->keys[static_cast<size_t>(contextKey_)];
			ImGui::TextDisabled("次のキーまでのつなぎ方");
			for (ExpressionInterpolation interpolation : { ExpressionInterpolation::kSmooth, ExpressionInterpolation::kLinear, ExpressionInterpolation::kStep }) {
				if (ImGui::MenuItem(ExpressionInterpolationLabel(interpolation), nullptr, key.interpolation == interpolation)) {
					key.interpolation = interpolation;
				}
			}
			ImGui::Separator();
			if (ImGui::MenuItem("このキーを消す", "Delete")) {
				track->keys.erase(track->keys.begin() + contextKey_);
				selectedTrack_.clear();
				selectedKey_ = -1;
			}
		}
		ImGui::EndPopup();
	}
	ImGui::SetCursorScreenPos(ImVec2(origin.x, rowsTop + areaHeight));
	ImGui::Dummy(ImVec2(width, 2.0f));
	ImGui::EndChild();
}

void ExpressionTimelineEditor::DrawSelectedKey(float duration) {
	ExpressionTrack* track = selectedTrack_.empty() ? nullptr : CurrentClip().FindTrack(selectedTrack_);
	if (track == nullptr || selectedKey_ < 0 || selectedKey_ >= static_cast<int>(track->keys.size())) {
		ImGui::TextDisabled("キーを選ぶと、ここで時間・強さ・つなぎ方を変えられます");
		return;
	}
	ExpressionKey& key = track->keys[static_cast<size_t>(selectedKey_)];
	ImGui::Text("選んだキー: %s", selectedTrack_.c_str());
	ImGui::SameLine();
	ImGui::SetNextItemWidth(110.0f);
	float time = key.time;
	if (ImGui::DragFloat("時間", &time, 0.01f, 0.0f, duration, "%.2f 秒", ImGuiSliderFlags_AlwaysClamp)) {
		// 時間を変えたら、並び直して、選んでいるキーを追いかける
		key.time = std::clamp(time, 0.0f, (std::max)(duration, 0.0f));
		const ExpressionKey moved = key;
		track->SortKeys();
		for (size_t k = 0; k < track->keys.size(); ++k) {
			if (track->keys[k].time == moved.time && track->keys[k].weight == moved.weight) {
				selectedKey_ = static_cast<int>(k);
			}
		}
		time_ = moved.time;
		return;
	}
	ImGui::SameLine();
	ImGui::SetNextItemWidth(140.0f);
	// 打って入れた値も 0〜1 にする（ファイルを読むときも 0〜1 にするので、保存した値と読み直した値がずれないように）
	ImGui::SliderFloat("強さ", &key.weight, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
	ImGui::SameLine();
	ImGui::SetNextItemWidth(110.0f);
	if (ImGui::BeginCombo("つなぎ方", ExpressionInterpolationLabel(key.interpolation))) {
		for (ExpressionInterpolation interpolation : { ExpressionInterpolation::kSmooth, ExpressionInterpolation::kLinear, ExpressionInterpolation::kStep }) {
			if (ImGui::Selectable(ExpressionInterpolationLabel(interpolation), key.interpolation == interpolation)) {
				key.interpolation = interpolation;
			}
		}
		ImGui::EndCombo();
	}
	if (ImGui::IsItemHovered()) {
		ImGui::SetTooltip("このキーから、次のキーまでの変わり方\nなめらか: 始まりと終わりを、ゆっくり / まっすぐ: 同じ速さで / パッと: 次のキーで、急に変わる");
	}
	ImGui::SameLine();
	if (ImGui::Button("消す")) {
		track->keys.erase(track->keys.begin() + selectedKey_);
		selectedTrack_.clear();
		selectedKey_ = -1;
	}
}

void ExpressionTimelineEditor::DrawCopyPopup() {
	if (copyRequested_) {
		ImGui::OpenPopup("ほかのモデルからコピー###CopyExpressionTimeline");
		copyRequested_ = false;
	}
	if (!ImGui::BeginPopupModal("ほかのモデルからコピー###CopyExpressionTimeline", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	if (copySources_.empty()) {
		ImGui::TextUnformatted("ほかのモデルの表情のタイムライン（.face.json）が見つかりません");
	} else {
		ImGui::TextUnformatted("写す元（ほかのモデルの、表情のタイムライン）");
		ComboString("##copySource", copySource_, copySources_, 360.0f);
		ExpressionTimeline source;
		(void)ReadTimelineFile(copySource_, source);
		const bool hasCurrent = !animationKey_.empty() && source.Find(animationKey_) != nullptr;
		ImGui::Text("このファイルの、表情を付けたアニメーション: %zu 個", source.animations.size());
		ImGui::BeginDisabled(!hasCurrent);
		if (ImGui::Button("今のアニメーションだけ写す")) {
			copyMessage_ = CopyFrom(copySource_, animationKey_) ? "写しました（保存するまで、ファイルには書きません）" : "写せませんでした";
		}
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip(hasCurrent ? "今選んでいるアニメーションの表情を、写す元のもので置き換える"
				: "写す元に、今選んでいるアニメーションの表情がありません");
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(source.animations.empty());
		if (ImGui::Button("すべて写す")) {
			copyMessage_ = CopyFrom(copySource_, std::string()) ? "写しました（同じアニメーションは上書き。保存するまで、ファイルには書きません）" : "写せませんでした";
		}
		ImGui::EndDisabled();
		if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::SetTooltip("写す元のすべてのアニメーションの表情を写す（同じアニメーションは置き換え、ほかはそのまま）");
		}
		ImGui::TextDisabled("表情は VRM の名前（happy など）で写すので、ほかのモデルにも、そのまま使えます");
	}
	if (!copyMessage_.empty()) {
		ImGui::TextColored(ImVec4(0.53f, 0.85f, 0.77f, 1.0f), "%s", copyMessage_.c_str());
	}
	if (ImGui::Button("閉じる")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void ExpressionTimelineEditor::DrawConfirmPopup() {
	if (confirmRequested_) {
		ImGui::OpenPopup("表情のタイムラインを切り替え###ExpressionTimelineConfirm");
		confirmRequested_ = false;
	}
	if (!ImGui::BeginPopupModal("表情のタイムラインを切り替え###ExpressionTimelineConfirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::Text("%s の表情のタイムラインに、保存していない変更があります。", AssetCatalog::FileNameOf(modelPath_).c_str());
	auto openPending = [this]() {
		(void)Load(pendingModelPath_);
		if (pendingSelectAnimation_) {
			animationFile_ = pendingFile_;
			animationClip_ = pendingClip_;
		}
		time_ = 0.0f;
		playing_ = false;
	};
	if (ImGui::Button("保存して切り替え")) {
		(void)Save();
		openPending();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("保存せずに切り替え")) {
		openPending();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("やめる")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void ExpressionTimelineEditor::DrawResetPopup() {
	if (resetRequested_) {
		ImGui::OpenPopup("表情のタイムラインをリセット###ExpressionTimelineReset");
		resetRequested_ = false;
	}
	if (!ImGui::BeginPopupModal("表情のタイムラインをリセット###ExpressionTimelineReset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted("最後に保存した状態に戻します（Ctrl+Z で、リセットの前に戻せます）。");
	if (ImGui::Button("リセット")) {
		Reset();
		ImGui::CloseCurrentPopup();
	}
	ImGui::SameLine();
	if (ImGui::Button("やめる")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

#endif

} // namespace Engine
