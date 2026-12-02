#include "GameInput.h"

using namespace Engine;

namespace Shooter {

bool IsConfirmPressed(Input* input) {
	bool pressed = input->GetKeyboard().TriggerKey(DIK_RETURN)
		|| input->GetKeyboard().TriggerKey(DIK_NUMPADENTER)
		|| input->GetKeyboard().TriggerKey(DIK_SPACE)
		|| input->GetMouse().TriggerButton(MouseButton::kLeft);

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		const Gamepad& pad = input->GetGamepad(padIndex);
		pressed = pressed || pad.TriggerButton(GamepadButton::kStart) || pad.TriggerButton(GamepadButton::kA);
	}
	return pressed;
}

bool IsBackPressed(Input* input) {
	bool pressed = input->GetKeyboard().TriggerKey(DIK_ESCAPE) || input->GetKeyboard().TriggerKey(DIK_BACK);

	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		pressed = pressed || input->GetGamepad(padIndex).TriggerButton(GamepadButton::kB);
	}
	return pressed;
}

bool IsPausePressed(Input* input) {
	bool pressed = input->GetKeyboard().TriggerKey(DIK_ESCAPE);
	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		pressed = pressed || input->GetGamepad(padIndex).TriggerButton(GamepadButton::kStart);
	}
	return pressed;
}

bool IsMenuConfirmPressed(Input* input) {
	bool pressed = input->GetKeyboard().TriggerKey(DIK_SPACE);
	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		pressed = pressed || input->GetGamepad(padIndex).TriggerButton(GamepadButton::kA);
	}
	return pressed;
}

MenuNavInput ReadMenuNav(Input* input) {
	const Keyboard& keyboard = input->GetKeyboard();
	MenuNavInput nav;
	nav.upPressed = keyboard.TriggerKey(DIK_W) || keyboard.TriggerKey(DIK_UP);
	nav.downPressed = keyboard.TriggerKey(DIK_S) || keyboard.TriggerKey(DIK_DOWN);
	const int padIndex = input->GetFirstConnectedGamepadIndex();
	if (padIndex >= 0) {
		const Gamepad& pad = input->GetGamepad(padIndex);
		nav.upPressed = nav.upPressed || pad.TriggerButton(GamepadButton::kDpadUp);
		nav.downPressed = nav.downPressed || pad.TriggerButton(GamepadButton::kDpadDown);
		nav.stickY = pad.GetLeftStick().y;
	}
	return nav;
}

std::unique_ptr<Sprite> CreateColorBox(AssetFactory* assetFactory, float x, float y, float width, float height, const Vector4& color) {
	std::unique_ptr<Sprite> sprite = assetFactory->CreateSprite(width, height); // 白テクスチャの板
	sprite->SetColor(color);
	sprite->SetPosition(Vector2{ x, y });
	return sprite;
}

} // namespace Shooter
