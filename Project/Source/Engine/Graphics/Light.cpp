#include "Light.h"

#include "Editor/InspectorUtil.h"
#include "Serialization/Json.h"
#include "Core/ImGuiManager.h" // ImGui を使う箇所は、ImGuiManager.h をインクルードする

namespace Engine {

void Light::OnInspect(InspectorFields& fields) {
    fields.Color("Color", directionalLight_.color);
    fields.Float3("Direction", directionalLight_.direction, 0.01f);
    fields.Float("Intensity", directionalLight_.intensity, 0.01f, 0.0f, 100.0f);
}

} // namespace Engine
