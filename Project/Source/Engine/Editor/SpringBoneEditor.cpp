#include "SpringBoneEditor.h"

#include <vector>

#include "Core/DebugUtil.h"
#include "Editor/AssetCatalog.h"
#ifdef USE_IMGUI
#include "Animation/SpringBone.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする
#include "Scene/PlacedModel.h"
#include "Scene/ScenePlacement.h"
#endif

namespace Engine {

// ---- ファイル（どのビルドでも） ----

void SpringBoneEditor::Open(const std::string& modelPath) {
	open_ = true;
	focusRequested_ = true;
	if (modelPath == modelPath_) {
		return; // もう開いている
	}
	if (HasUnsavedChanges()) {
		confirmRequested_ = true; // 保存していない変更がある: どうするか聞く
		pendingModelPath_ = modelPath;
		return;
	}
	(void)Load(modelPath);
}

bool SpringBoneEditor::Load(const std::string& modelPath) {
	if (!modelPath_.empty()) {
		ClearEditingSpringBoneProfile(modelPath_); // 前のモデルは、ファイルの内容に戻す
	}
	modelPath_ = modelPath;
	profilePath_ = modelPath.empty() ? std::string() : SpringProfilePathFor(modelPath);
	ClearEditingSpringBoneProfile(modelPath_);
	profile_ = modelPath_.empty() ? SpringBoneProfile{} : GetSpringBoneProfile(modelPath_);
	saved_ = WriteSpringBoneProfile(profile_);
	revision_ = GetSpringBoneProfileRevision(profilePath_);
	return true;
}

bool SpringBoneEditor::Save() {
	if (profilePath_.empty()) {
		return false;
	}
	std::string error;
	if (!SaveSpringBoneProfile(profilePath_, profile_, error)) {
		DebugUtil::Log("[SpringBone] " + error + "\n");
		return false;
	}
	saved_ = WriteSpringBoneProfile(profile_);
	revision_ = GetSpringBoneProfileRevision(profilePath_);
	ClearEditingSpringBoneProfile(modelPath_); // 保存した内容（ファイル）を使う
	DebugUtil::Log("[SpringBone] 保存しました: " + profilePath_ + "\n");
	return true;
}

void SpringBoneEditor::Reset() {
	if (modelPath_.empty()) {
		return;
	}
	std::string error;
	SpringBoneProfile saved;
	if (ParseSpringBoneProfile(saved_, saved, error)) {
		profile_ = saved;
	}
	ClearEditingSpringBoneProfile(modelPath_);
}

bool SpringBoneEditor::HasUnsavedChanges() const {
	return !modelPath_.empty() && WriteSpringBoneProfile(profile_) != saved_;
}

void SpringBoneEditor::ApplyEditing() {
	if (modelPath_.empty()) {
		return;
	}
	if (HasUnsavedChanges()) {
		SetEditingSpringBoneProfile(modelPath_, profile_);
	} else {
		ClearEditingSpringBoneProfile(modelPath_);
	}
}

// ---- 画面 ----

#ifdef USE_IMGUI

namespace {

	// 倍率を編集する（変えたら true）
	bool DrawSettings(SpringGroupSettings& settings) {
		bool changed = false;
		changed |= ImGui::Checkbox("揺らす", &settings.enabled);
		ImGui::BeginDisabled(!settings.enabled);
		ImGui::PushItemWidth(160.0f);
		changed |= ImGui::DragFloat("硬さ", &settings.stiffness, 0.01f, 0.0f, 4.0f, "x %.2f");
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("大きいほど、元の向きに早く戻る（揺れが小さくなる）");
		}
		changed |= ImGui::DragFloat("重力", &settings.gravity, 0.01f, -4.0f, 4.0f, "x %.2f");
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("大きいほど、下に垂れる（VRM の重力が 0 なら、変わらない）");
		}
		changed |= ImGui::DragFloat("空気抵抗", &settings.drag, 0.01f, 0.0f, 4.0f, "x %.2f");
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("大きいほど、揺れがすぐ収まる（VRM の空気抵抗が 0 なら、変わらない）");
		}
		changed |= ImGui::DragFloat("当たり判定", &settings.hitRadius, 0.01f, 0.0f, 4.0f, "x %.2f");
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("骨の先の当たり判定の大きさ。大きいほど、体から離れる（突き抜けにくい）");
		}
		ImGui::PopItemWidth();
		ImGui::EndDisabled();
		if (!settings.IsDefault()) {
			if (ImGui::SmallButton("すべて 1 に戻す")) {
				settings = SpringGroupSettings{};
				changed = true;
			}
		}
		return changed;
	}

} // namespace

void SpringBoneEditor::Draw(ScenePlacement* placement) {
	// 外でファイルを書き換えたら、保存していない変更がなければ読み直す
	if (!profilePath_.empty() && GetSpringBoneProfileRevision(profilePath_) != revision_) {
		if (!HasUnsavedChanges()) {
			(void)Load(modelPath_);
		}
		revision_ = GetSpringBoneProfileRevision(profilePath_);
	}
	ApplyEditing();
	if (!open_) {
		return;
	}

	ImGui::SetNextWindowSize(ImVec2(460.0f, 640.0f), ImGuiCond_FirstUseEver);
	if (focusRequested_) {
		ImGui::SetNextWindowFocus();
		focusRequested_ = false;
	}
	const std::string title = (modelPath_.empty() ? std::string("揺れものの設定") : "揺れものの設定 - " + AssetCatalog::FileNameOf(modelPath_) + (HasUnsavedChanges() ? " *" : "")) +
		"###SpringBoneEditor";
	if (ImGui::Begin(title.c_str(), &open_)) {
		if (modelPath_.empty()) {
			ImGui::TextWrapped("置いたモデル（VRM）の詳細パネルの「揺れもの」にある「髪・胸・服ごとの設定」から開きます。");
		} else {
			// VRM の名前ごとのまとまり（このモデルを置いたものから取る）
			std::vector<SpringBoneSystem::Group> groups;
			if (placement != nullptr) {
				for (PlacedObject* object : placement->GetObjects()) {
					PlacedModel* model = dynamic_cast<PlacedModel*>(object);
					if (model != nullptr && model->GetModelPath() == modelPath_ && model->GetObject3d() != nullptr &&
						model->GetObject3d()->GetSpringBones() != nullptr) {
						groups = model->GetObject3d()->GetSpringBones()->GetGroups();
						break;
					}
				}
			}

			ImGui::TextDisabled("%s", profilePath_.c_str());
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
				ImGui::SetTooltip("最後に保存した状態に戻す（保存していない変更は消える）");
			}
			ImGui::TextWrapped("VRM で決めた値に掛ける倍率です（1 でそのまま）。このモデルを置いたもの・ゲームで出したもの、すべてに効きます。"
				"編集した値は、保存する前から揺れ方に出ます。");
			ImGui::Separator();

			// 分類（髪・胸・服）ごと
			for (size_t c = 0; c < kSpringCategoryCount; ++c) {
				const SpringCategory category = static_cast<SpringCategory>(c);
				size_t joints = 0;
				for (const SpringBoneSystem::Group& group : groups) {
					if (profile_.CategoryOf(group.name) == category) {
						joints += group.jointCount;
					}
				}
				const std::string header = std::string(SpringCategoryLabel(category)) +
					(groups.empty() ? std::string() : "（骨 " + std::to_string(joints) + " 本）") + "###category" + std::to_string(c);
				ImGui::PushID(static_cast<int>(c));
				if (ImGui::CollapsingHeader(header.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::Indent();
					(void)DrawSettings(profile_.categories[c]);
					ImGui::Unindent();
				}
				ImGui::PopID();
			}

			// VRM の名前ごと（分類の選び直しと、さらに掛ける倍率）
			if (ImGui::CollapsingHeader("細かく（VRM の名前ごと）")) {
				if (groups.empty()) {
					ImGui::TextWrapped("このモデルを今のシーンに置くと、VRM の名前（Hair・Bust・Hood など）の一覧が出ます。");
				}
				const char* categoryLabels[kSpringCategoryCount] = {
					SpringCategoryLabel(SpringCategory::kHair), SpringCategoryLabel(SpringCategory::kBust), SpringCategoryLabel(SpringCategory::kClothes),
				};
				for (const SpringBoneSystem::Group& group : groups) {
					ImGui::PushID(group.name.c_str());
					const std::string label = (group.name.empty() ? std::string("（名前なし）") : group.name) +
						"（" + SpringCategoryLabel(profile_.CategoryOf(group.name)) + "・列 " + std::to_string(group.chainCount) +
						"・骨 " + std::to_string(group.jointCount) + " 本）###group";
					if (ImGui::TreeNode(label.c_str())) {
						// 分類（自動で決めたものと同じなら、選び直しを外す）
						int category = static_cast<int>(profile_.CategoryOf(group.name));
						ImGui::SetNextItemWidth(120.0f);
						if (ImGui::Combo("分類", &category, categoryLabels, static_cast<int>(kSpringCategoryCount))) {
							const SpringCategory selected = static_cast<SpringCategory>(category);
							if (selected == ClassifySpringChain(group.name)) {
								profile_.categoryOverrides.erase(group.name);
							} else {
								profile_.categoryOverrides[group.name] = selected;
							}
						}
						ImGui::TextDisabled("分類の倍率に、さらに掛ける値");
						SpringGroupSettings settings;
						if (const auto found = profile_.groups.find(group.name); found != profile_.groups.end()) {
							settings = found->second;
						}
						if (DrawSettings(settings)) {
							if (settings.IsDefault()) {
								profile_.groups.erase(group.name);
							} else {
								profile_.groups[group.name] = settings;
							}
						}
						ImGui::TreePop();
					}
					ImGui::PopID();
				}
			}
		}
		DrawConfirmPopup();
		DrawResetPopup();
	}
	ImGui::End();
}

void SpringBoneEditor::DrawResetPopup() {
	if (resetRequested_) {
		ImGui::OpenPopup("リセット###SpringBoneReset");
		resetRequested_ = false;
	}
	if (ImGui::BeginPopupModal("リセット###SpringBoneReset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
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

void SpringBoneEditor::DrawConfirmPopup() {
	if (confirmRequested_) {
		ImGui::OpenPopup("保存していない変更###SpringBoneConfirm");
		confirmRequested_ = false;
	}
	if (ImGui::BeginPopupModal("保存していない変更###SpringBoneConfirm", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::Text("%s の揺れものの設定に、保存していない変更があります。", AssetCatalog::FileNameOf(modelPath_).c_str());
		ImGui::Text("%s の設定を開く前に、どうしますか？", AssetCatalog::FileNameOf(pendingModelPath_).c_str());
		if (ImGui::Button("保存して開く")) {
			if (Save()) {
				(void)Load(pendingModelPath_);
				ImGui::CloseCurrentPopup();
			}
		}
		ImGui::SameLine();
		if (ImGui::Button("保存せずに開く")) {
			Reset();
			(void)Load(pendingModelPath_);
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
