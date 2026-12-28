#include "InspectorFields.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <typeinfo>

#include "InspectorUtil.h"
#include "Serialization/Json.h"
#include "Math/TransformMatrix.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

// ===== InspectorFields =====

std::string InspectorFields::KeyOf(const char* name) {
	const std::string text = name;
	const size_t hidden = text.find("##");
	return hidden == std::string::npos ? text : text.substr(0, hidden);
}

void InspectorFields::Float([[maybe_unused]] const char* name, float& value, [[maybe_unused]] float speed, [[maybe_unused]] float min,
	[[maybe_unused]] float max, [[maybe_unused]] const char* format) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::DragFloat(name, &value, speed, min, max, format, min < max ? ImGuiSliderFlags_AlwaysClamp : 0);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), value); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), value); break;
	default: break;
	}
}

void InspectorFields::Int([[maybe_unused]] const char* name, int& value, [[maybe_unused]] int min, [[maybe_unused]] int max) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		if (ImGuiEx::InputInt(name, &value)) {
			if (min < max) {
				value = value < min ? min : (value > max ? max : value);
			}
			changed_ = true;
		}
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), value); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), value); break;
	default: break;
	}
}

void InspectorFields::Bool([[maybe_unused]] const char* name, bool& value) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::Checkbox(name, &value);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), value); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), value); break;
	default: break;
	}
}

void InspectorFields::Float2([[maybe_unused]] const char* name, Vector2& value, [[maybe_unused]] float speed) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::DragFloat2(name, &value.x, speed);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), value); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), value); break;
	default: break;
	}
}

void InspectorFields::Vector3Field([[maybe_unused]] const char* name, Vector3& value, [[maybe_unused]] float speed, [[maybe_unused]] bool angles) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= angles ? InspectorUI::DragAngles3(name, value) : ImGui::DragFloat3(name, &value.x, speed);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), value); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), value); break;
	default: break;
	}
}

void InspectorFields::Float3(const char* name, Vector3& value, float speed) {
	Vector3Field(name, value, speed, false);
}

void InspectorFields::Color([[maybe_unused]] const char* name, Vector4& rgba) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::ColorEdit4(name, &rgba.x);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), rgba); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), rgba); break;
	default: break;
	}
}

void InspectorFields::Color([[maybe_unused]] const char* name, Vector3& rgb) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::ColorEdit3(name, &rgb.x);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), rgb); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), rgb); break;
	default: break;
	}
}

void InspectorFields::Angle([[maybe_unused]] const char* name, float& radians, [[maybe_unused]] float minDegrees, [[maybe_unused]] float maxDegrees) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::SliderAngle(name, &radians, minDegrees, maxDegrees);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), radians); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), radians); break;
	default: break;
	}
}

void InspectorFields::Enum([[maybe_unused]] const char* name, int& index, [[maybe_unused]] const char* const* labels, int count) {
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		changed_ |= ImGui::Combo(name, &index, labels, count);
#endif
		break;
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), index); break;
	case Mode::kLoad: {
		int loaded = index;
		if (InspectorJson::Read(*in_, KeyOf(name), loaded) && loaded >= 0 && loaded < count) {
			index = loaded;
			changed_ = true;
		}
		break;
	}
	default: break;
	}
}

void InspectorFields::Asset([[maybe_unused]] const char* name, std::string& path, [[maybe_unused]] AssetKind kind) {
	switch (mode_) {
	case Mode::kDraw: {
#ifdef USE_IMGUI
		ImGui::PushID(name);
		const float buttonSize = ImGui::GetFrameHeight();
		const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
		const float width = ImGui::CalcItemWidth();

		// ファイル名のボタン（コンテンツブラウザからのドラッグを受け付ける）
		const std::string label = path.empty() ? std::string("（なし）") : AssetCatalog::FileNameOf(path);
		ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
		if (ImGui::Button(label.c_str(), ImVec2((std::max)(width - buttonSize - spacing, 1.0f), 0.0f))) {
			ImGui::OpenPopup("##picker");
		}
		ImGui::PopStyleVar();
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("%s\n（コンテンツブラウザからドラッグして、差し替えられます）", path.empty() ? "なし" : path.c_str());
		}
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(AssetCatalog::kDragPayloadType)) {
				const std::string dropped(static_cast<const char*>(payload->Data));
				if (AssetCatalog::KindOf(AssetCatalog::ToPath(dropped)) == kind) {
					path = dropped;
					changed_ = true;
				}
			}
			ImGui::EndDragDropTarget();
		}
		ImGui::SameLine(0.0f, spacing);
		if (ImGui::Button("x", ImVec2(buttonSize, 0.0f)) && !path.empty()) {
			path.clear();
			changed_ = true;
		}
		if (ImGui::IsItemHovered()) {
			ImGui::SetTooltip("なしにする");
		}
		ImGui::SameLine(0.0f, spacing);
		ImGui::TextUnformatted(KeyOf(name).c_str());

		// 一覧から選ぶ
		if (ImGui::BeginPopup("##picker")) {
			ImGui::TextDisabled("%s を選ぶ", AssetCatalog::KindName(kind));
			ImGui::Separator();
			if (ImGui::Selectable("（なし）", path.empty())) {
				path.clear();
				changed_ = true;
			}
			for (const std::string& candidate : AssetCatalog::List(kind)) {
				if (ImGui::Selectable(candidate.c_str(), candidate == path)) {
					path = candidate;
					changed_ = true;
				}
			}
			ImGui::EndPopup();
		}
		ImGui::PopID();
#endif
		break;
	}
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), path); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), path); break;
	default: break;
	}
}

void InspectorFields::String([[maybe_unused]] const char* name, std::string& value) {
	switch (mode_) {
	case Mode::kDraw: {
#ifdef USE_IMGUI
		char buffer[256];
		snprintf(buffer, sizeof(buffer), "%s", value.c_str());
		if (ImGui::InputText(name, buffer, sizeof(buffer))) {
			value = buffer;
			changed_ = true;
		}
#endif
		break;
	}
	case Mode::kSave: InspectorJson::Write(*out_, KeyOf(name), value); break;
	case Mode::kLoad: changed_ |= InspectorJson::Read(*in_, KeyOf(name), value); break;
	default: break;
	}
}

void InspectorFields::BindGizmo(uint32_t operation, Vector3& value) {
	if ((gizmoOperations_ & operation) != 0) {
		return; // 同じ操作は、最初に書いた項目だけ
	}
	if (mode_ == Mode::kCollect) {
		gizmoOperations_ |= operation;
		if (operation == GizmoOperation::kTranslate) {
			transform_.translate = value;
		} else if (operation == GizmoOperation::kRotate) {
			transform_.rotate = value;
		} else {
			transform_.scale = value;
		}
	} else if (mode_ == Mode::kApplyTransform) {
		gizmoOperations_ |= operation;
		value = operation == GizmoOperation::kTranslate ? transform_.translate
			: operation == GizmoOperation::kRotate ? transform_.rotate : transform_.scale;
		changed_ = true;
	}
}

void InspectorFields::Position(const char* name, Vector3& translate, float speed) {
	BindGizmo(GizmoOperation::kTranslate, translate);
	Vector3Field(name, translate, speed, false);
}

void InspectorFields::Rotation(const char* name, Vector3& radians) {
	BindGizmo(GizmoOperation::kRotate, radians);
	Vector3Field(name, radians, 0.0f, true);
}

void InspectorFields::Scale(const char* name, Vector3& scale, float speed) {
	BindGizmo(GizmoOperation::kScale, scale);
	Vector3Field(name, scale, speed, false);
}

void InspectorFields::Transform(const char* name, WorldTransform& transform) {
	// 保存: { "Translate": [...], "Rotate": [...], "Scale": [...] } を、name の中に入れる
	JsonValue* parentOut = out_;
	const JsonValue* parentIn = in_;
	JsonValue group = JsonValue::MakeObject();
	if (mode_ == Mode::kSave) {
		out_ = &group;
	} else if (mode_ == Mode::kLoad) {
		const JsonValue* found = in_->Find(KeyOf(name));
		if (found == nullptr || !found->IsObject()) {
			return;
		}
		in_ = found;
	}
#ifdef USE_IMGUI
	if (mode_ == Mode::kDraw) {
		ImGui::SeparatorText(KeyOf(name).c_str());
		ImGui::PushID(name);
	}
#endif

	Position("Translate", transform.translate);
	Rotation("Rotate", transform.rotate);
	Scale("Scale", transform.scale);

#ifdef USE_IMGUI
	if (mode_ == Mode::kDraw) {
		ImGui::PopID();
	}
#endif
	if (mode_ == Mode::kSave) {
		out_ = parentOut;
		out_->Set(KeyOf(name), std::move(group));
	}
	in_ = parentIn;
}

void InspectorFields::Child(const char* name, IInspectable* child) {
	if (child == nullptr) {
		return;
	}
	switch (mode_) {
	case Mode::kDraw:
#ifdef USE_IMGUI
		ImGui::PushID(name);
		if (ImGui::TreeNodeEx(KeyOf(name).c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth, "%s (%s)",
			KeyOf(name).c_str(), child->GetInspectorTypeName())) {
			changed_ |= child->DrawInspector();
			ImGui::TreePop();
		}
		ImGui::PopID();
#endif
		break;
	case Mode::kSave: {
		JsonValue values = JsonValue::MakeObject();
		child->SaveOverride(values);
		out_->Set(KeyOf(name), std::move(values));
		break;
	}
	case Mode::kLoad:
		if (const JsonValue* values = in_->Find(KeyOf(name)); values != nullptr && values->IsObject()) {
			child->LoadOverride(*values);
			changed_ = true;
		}
		break;
	case Mode::kCollect:
		if (!childBounds_) {
			childBounds_ = child->GetInspectorBounds();
		}
		break;
	default:
		break;
	}
}

void InspectorFields::Text([[maybe_unused]] const char* text) {
#ifdef USE_IMGUI
	if (mode_ == Mode::kDraw) {
		ImGui::TextDisabled("%s", text);
	}
#endif
}

void InspectorFields::Separator([[maybe_unused]] const char* label) {
#ifdef USE_IMGUI
	if (mode_ == Mode::kDraw) {
		if (label != nullptr) {
			ImGui::SeparatorText(label);
		} else {
			ImGui::Separator();
		}
	}
#endif
}

bool InspectorFields::Button([[maybe_unused]] const char* label) {
#ifdef USE_IMGUI
	if (mode_ == Mode::kDraw) {
		return ImGui::Button(label);
	}
#endif
	return false;
}

// ===== Inspectable =====

const char* Inspectable::GetInspectorTypeName() const {
	if (typeName_.empty()) {
		// typeid の名前（MSVC では "class Game::Player"）から、"class " / "struct " と名前空間を除く
		std::string name = typeid(*this).name();
		for (const char* prefix : { "class ", "struct " }) {
			if (name.rfind(prefix, 0) == 0) {
				name = name.substr(std::char_traits<char>::length(prefix));
			}
		}
		const size_t scope = name.rfind("::");
		typeName_ = scope == std::string::npos ? name : name.substr(scope + 2);
	}
	return typeName_.c_str();
}

bool Inspectable::DrawInspector() {
	InspectorFields fields(InspectorFields::Mode::kDraw);
	OnInspect(fields);
	if (fields.IsChanged()) {
		OnInspectorChanged();
	}
	return fields.IsChanged();
}

void Inspectable::SaveOverride(JsonValue& out) const {
	InspectorFields fields(InspectorFields::Mode::kSave);
	fields.SetJson(&out);
	Visit(fields);
}

void Inspectable::LoadOverride(const JsonValue& in) {
	InspectorFields fields(InspectorFields::Mode::kLoad);
	fields.SetJson(&in);
	OnInspect(fields);
	OnInspectorChanged();
}

uint32_t Inspectable::GetGizmoOperations() const {
	InspectorFields fields(InspectorFields::Mode::kCollect);
	Visit(fields);
	return fields.GetGizmoOperations();
}

InspectorTransform Inspectable::GetGizmoTransform() const {
	InspectorFields fields(InspectorFields::Mode::kCollect);
	Visit(fields);
	return fields.GetGizmoTransform();
}

void Inspectable::SetGizmoTransform(const InspectorTransform& transform) {
	InspectorFields fields(InspectorFields::Mode::kApplyTransform);
	fields.SetGizmoTransform(transform);
	OnInspect(fields);
	if (fields.IsChanged()) {
		OnInspectorChanged();
	}
}

std::optional<InspectorBounds> Inspectable::GetInspectorBounds() const {
	InspectorFields fields(InspectorFields::Mode::kCollect);
	Visit(fields);
	if (fields.GetChildBounds()) {
		return fields.GetChildBounds();
	}
	if ((fields.GetGizmoOperations() & GizmoOperation::kTranslate) == 0) {
		return std::nullopt;
	}
	// 位置に、小さな箱を出す（回転・拡大の項目があれば、それも使う）
	const InspectorTransform& transform = fields.GetGizmoTransform();
	InspectorBounds bounds;
	bounds.min = { -0.25f, -0.25f, -0.25f };
	bounds.max = { 0.25f, 0.25f, 0.25f };
	bounds.world = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	return bounds;
}

} // namespace Engine
