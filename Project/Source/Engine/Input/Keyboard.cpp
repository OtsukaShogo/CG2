#include "Keyboard.h"
#include <cassert>
#include <cstring>

namespace Engine {

void Keyboard::Initialize(IDirectInput8* directInput, HWND hwnd) {
	HRESULT result;

	result = directInput->CreateDevice(GUID_SysKeyboard, device_.GetAddressOf(), NULL);
	assert(SUCCEEDED(result));
	result = device_->SetDataFormat(&c_dfDIKeyboard);
	assert(SUCCEEDED(result));
	result = device_->SetCooperativeLevel(hwnd, DISCL_FOREGROUND | DISCL_NONEXCLUSIVE | DISCL_NOWINKEY);
	assert(SUCCEEDED(result));
}

// Trigger/Release判定に使うため、更新前に前フレームの状態を保存してから最新の状態を取得する
void Keyboard::Update() {
	std::memcpy(keyPrev_, key_, sizeof(key_));
	device_->Acquire();
	// 取得に失敗した（ウィンドウが非アクティブ等でデバイスを失った）場合は、押されたままにならないよう全キーを離した状態にする
	if (FAILED(device_->GetDeviceState(sizeof(key_), key_))) {
		std::memset(key_, 0, sizeof(key_));
	}
}

void Keyboard::Finalize() {
	device_.Reset();
}

bool Keyboard::PushKey(BYTE keyCode) const {
	if (blocked_) return false;
	return key_[keyCode] != 0;
}

bool Keyboard::UpKey(BYTE keyCode) const {
	if (blocked_) return true; // 押されていない扱い
	return key_[keyCode] == 0;
}

bool Keyboard::TriggerKey(BYTE keyCode) const {
	if (blocked_) return false;
	return key_[keyCode] != 0 && keyPrev_[keyCode] == 0;
}

BYTE Keyboard::KeyCodeFromName(const std::string& name) {
	struct Entry {
		const char* name;
		BYTE code;
	};
	static constexpr Entry kKeys[] = {
		{ "a", DIK_A }, { "b", DIK_B }, { "c", DIK_C }, { "d", DIK_D }, { "e", DIK_E }, { "f", DIK_F }, { "g", DIK_G },
		{ "h", DIK_H }, { "i", DIK_I }, { "j", DIK_J }, { "k", DIK_K }, { "l", DIK_L }, { "m", DIK_M }, { "n", DIK_N },
		{ "o", DIK_O }, { "p", DIK_P }, { "q", DIK_Q }, { "r", DIK_R }, { "s", DIK_S }, { "t", DIK_T }, { "u", DIK_U },
		{ "v", DIK_V }, { "w", DIK_W }, { "x", DIK_X }, { "y", DIK_Y }, { "z", DIK_Z },
		{ "0", DIK_0 }, { "1", DIK_1 }, { "2", DIK_2 }, { "3", DIK_3 }, { "4", DIK_4 },
		{ "5", DIK_5 }, { "6", DIK_6 }, { "7", DIK_7 }, { "8", DIK_8 }, { "9", DIK_9 },
		{ "f1", DIK_F1 }, { "f2", DIK_F2 }, { "f3", DIK_F3 }, { "f4", DIK_F4 }, { "f5", DIK_F5 }, { "f6", DIK_F6 },
		{ "f7", DIK_F7 }, { "f8", DIK_F8 }, { "f9", DIK_F9 }, { "f10", DIK_F10 }, { "f11", DIK_F11 }, { "f12", DIK_F12 },
		{ "space", DIK_SPACE }, { "enter", DIK_RETURN }, { "return", DIK_RETURN }, { "escape", DIK_ESCAPE }, { "tab", DIK_TAB },
		{ "backspace", DIK_BACK }, { "up", DIK_UP }, { "down", DIK_DOWN }, { "left", DIK_LEFT }, { "right", DIK_RIGHT },
		{ "leftshift", DIK_LSHIFT }, { "rightshift", DIK_RSHIFT }, { "leftcontrol", DIK_LCONTROL }, { "rightcontrol", DIK_RCONTROL },
		{ "leftalt", DIK_LMENU }, { "rightalt", DIK_RMENU },
	};
	std::string lower = name;
	for (char& c : lower) {
		if (c >= 'A' && c <= 'Z') {
			c = static_cast<char>(c - 'A' + 'a');
		}
	}
	for (const Entry& entry : kKeys) {
		if (lower == entry.name) {
			return entry.code;
		}
	}
	return 0;
}

bool Keyboard::ReleaseKey(BYTE keyCode) const {
	if (blocked_) return false;
	return key_[keyCode] == 0 && keyPrev_[keyCode] != 0;
}

} // namespace Engine
