#include "PlacedObject.h"

#include "Math/TransformMatrix.h"

namespace Engine {

void PlacedObject::OnInspect(InspectorFields& fields) {
	fields.Transform("Transform", transform_);
	OnProperties(fields);
}

std::optional<InspectorBounds> PlacedObject::GetInspectorBounds() const {
	InspectorBounds bounds;
	bounds.min = { -0.5f, -0.5f, -0.5f };
	bounds.max = { 0.5f, 0.5f, 0.5f };
	bounds.world = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	return bounds;
}

void UnknownPlacedObject::SaveOverride(JsonValue& out) const {
	// 読んだ値をそのまま書き、位置などの変えられるもの（Transform）だけ、今の値にする
	JsonValue current = JsonValue::MakeObject();
	Inspectable::SaveOverride(current);
	out = values_;
	for (size_t i = 0; i < current.Size(); ++i) {
		out.Set(current.KeyAt(i), current.ValueAt(i));
	}
}

void UnknownPlacedObject::LoadOverride(const JsonValue& in) {
	values_ = in;
	Inspectable::LoadOverride(in);
}

void UnknownPlacedObject::OnProperties(InspectorFields& fields) {
	fields.Text("登録されていない型です（値は、そのまま保存し直します）。");
	fields.Text("ゲームのコードで、この型を登録すると、項目を編集できます。");
}

} // namespace Engine
