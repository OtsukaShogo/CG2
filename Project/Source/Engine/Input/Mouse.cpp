#include "Mouse.h"
#include <cassert>
#include <cstring>

#include "Core/WinApp.h"

namespace Engine {

void Mouse::Initialize(IDirectInput8* directInput, HWND hwnd) {
	hwnd_ = hwnd;

	HRESULT result;

	result = directInput->CreateDevice(GUID_SysMouse, device_.GetAddressOf(), NULL);
	assert(SUCCEEDED(result));
	result = device_->SetDataFormat(&c_dfDIMouse);
	assert(SUCCEEDED(result));
	result = device_->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE);
	assert(SUCCEEDED(result));
}

void Mouse::Update() {
	statePrev_ = state_;
	device_->Acquire();
	// 取得に失敗した場合は、ボタンが押されたまま・移動量が残ったままにならないようクリアする
	if (FAILED(device_->GetDeviceState(sizeof(DIMOUSESTATE), &state_))) {
		state_ = {};
	}

	UpdatePosition();
}

void Mouse::UpdatePosition() {
	POINT cursor{};
	RECT clientRect{};
	if (!GetCursorPos(&cursor) ||
		!ScreenToClient(hwnd_, &cursor) ||
		!GetClientRect(hwnd_, &clientRect)) {
		inside_ = false;
		return;
	}

	float clientWidth = static_cast<float>(clientRect.right - clientRect.left);
	float clientHeight = static_cast<float>(clientRect.bottom - clientRect.top);
	if (clientWidth <= 0.0f || clientHeight <= 0.0f) {
		inside_ = false;
		return;
	}

	// ゲーム画面を、ウィンドウの一部の矩形に表示している（エディタのビューポートなど）: その矩形を描画解像度に見立てる
	if (hasScreenRect_ && screenWidth_ > 0.0f && screenHeight_ > 0.0f) {
		const float localX = static_cast<float>(cursor.x) - screenLeft_;
		const float localY = static_cast<float>(cursor.y) - screenTop_;
		inside_ = localX >= 0.0f && localY >= 0.0f && localX < screenWidth_ && localY < screenHeight_;
		position_ = {
			localX * static_cast<float>(WinApp::kClientWidth) / screenWidth_,
			localY * static_cast<float>(WinApp::kClientHeight) / screenHeight_,
		};
		return;
	}

	// ゲーム画面は、ウィンドウの中に縦横比を保って表示している（余りは黒い帯）: その矩形を、描画解像度基準の座標にそろえる
	const GameScreenRect game = WinApp::FitGameScreen(clientWidth, clientHeight);
	const float localX = static_cast<float>(cursor.x) - game.left;
	const float localY = static_cast<float>(cursor.y) - game.top;
	inside_ = game.width > 0.0f && game.height > 0.0f && localX >= 0.0f && localY >= 0.0f && localX < game.width && localY < game.height;
	if (game.width <= 0.0f || game.height <= 0.0f) {
		return;
	}
	position_ = {
		localX * static_cast<float>(WinApp::kClientWidth) / game.width,
		localY * static_cast<float>(WinApp::kClientHeight) / game.height,
	};
}

void Mouse::SetScreenRect(float left, float top, float width, float height) {
	hasScreenRect_ = true;
	screenLeft_ = left;
	screenTop_ = top;
	screenWidth_ = width;
	screenHeight_ = height;
}

void Mouse::Finalize() {
	device_.Reset();
}

bool Mouse::PushButton(MouseButton button) const {
	if (blocked_) return false;
	return (state_.rgbButtons[static_cast<int>(button)] & 0x80) != 0;
}

bool Mouse::TriggerButton(MouseButton button) const {
	if (blocked_) return false;
	int i = static_cast<int>(button);
	return (state_.rgbButtons[i] & 0x80) != 0 && (statePrev_.rgbButtons[i] & 0x80) == 0;
}

bool Mouse::ReleaseButton(MouseButton button) const {
	if (blocked_) return false;
	int i = static_cast<int>(button);
	return (state_.rgbButtons[i] & 0x80) == 0 && (statePrev_.rgbButtons[i] & 0x80) != 0;
}

} // namespace Engine
