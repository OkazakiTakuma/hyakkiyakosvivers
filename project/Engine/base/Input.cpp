#include <cstdint>
#include "Input.h"
#include <cassert>
#include <cmath>
#include <Xinput.h>

#pragma comment(lib, "dinput8.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "xinput.lib")

namespace SVEngine {

using namespace Microsoft::WRL;

namespace {
float NormalizeRawGamepadAxis(SHORT value) {
	const float maxValue = value < 0 ? 32768.0f : 32767.0f;
	float normalized = static_cast<float>(value) / maxValue;
	if (normalized < -1.0f) {
		normalized = -1.0f;
	}
	if (normalized > 1.0f) {
		normalized = 1.0f;
	}
	return normalized;
}

Vector3 NormalizeGamepadStick(SHORT rawX, SHORT rawY, SHORT rawDeadZone) {
	const float x = NormalizeRawGamepadAxis(rawX);
	const float z = NormalizeRawGamepadAxis(rawY);
	const float length = std::sqrt((x * x) + (z * z));
	const float deadZone = static_cast<float>(rawDeadZone) / 32767.0f;
	if (length <= deadZone) {
		return {0.0f, 0.0f, 0.0f};
	}

    const float clampedLength = length > 1.0f ? 1.0f : length;
    const float adjustedLength = (clampedLength - deadZone) / (1.0f - deadZone);
	const float directionX = x / length;
	const float directionZ = z / length;
	return {directionX * adjustedLength, 0.0f, directionZ * adjustedLength};
}
}

/// <summary>
/// 共有インスタンスを取得します。
/// </summary>
Input* Input::GetInstance() {
	static Input sInstance;
	return &sInstance;
}

/// <summary>
/// 必要なリソースを準備し、オブジェクトを初期化します。
/// </summary>
/// <param name="winApp">ウィンドウ管理オブジェクトを指定します。</param>
void Input::Initialize(WinApp* winApp) {
	this->winApp_ = winApp;
	HRESULT hr;

    hr = DirectInput8Create(
		winApp->GetHInstance(),
		DIRECTINPUT_VERSION,
		IID_IDirectInput8,
		reinterpret_cast<void**>(directInput_.GetAddressOf()),
		nullptr
	);
	assert(SUCCEEDED(hr));

	hr = directInput_->CreateDevice(GUID_SysKeyboard, keyboard_.GetAddressOf(), NULL);
	assert(SUCCEEDED(hr));

	hr = keyboard_->SetDataFormat(&c_dfDIKeyboard);
	assert(SUCCEEDED(hr));

	hr = keyboard_->SetCooperativeLevel(winApp->GetHwnd(), DISCL_NONEXCLUSIVE | DISCL_NOWINKEY | DISCL_FOREGROUND);
	assert(SUCCEEDED(hr));

	hr = directInput_->CreateDevice(GUID_SysMouse, mouse_.GetAddressOf(), NULL);
	assert(SUCCEEDED(hr));

	hr = mouse_->SetDataFormat(&c_dfDIMouse2);
	assert(SUCCEEDED(hr));

	hr = mouse_->SetCooperativeLevel(winApp->GetHwnd(), DISCL_NONEXCLUSIVE | DISCL_FOREGROUND);
	assert(SUCCEEDED(hr));
}

/// <summary>
/// 毎フレームの状態更新を行います。
/// </summary>
void Input::Update() {
	memcpy(previousKeys_, keys_, sizeof(keys_));
	previousMouseState_ = mouseState_;
	previousGamepadLeftStick_ = gamepadLeftStick_;
	previousGamepadButtons_ = gamepadButtons_;
	mouseWheelDelta_ = 0;
	mouseMoveX_ = 0;
	mouseMoveY_ = 0;
	isGamepadConnected_ = false;
	gamepadLeftStick_ = {0.0f, 0.0f, 0.0f};
	gamepadRightStick_ = {0.0f, 0.0f, 0.0f};
	gamepadButtons_ = 0;

	HRESULT hr = keyboard_->Acquire();

	hr = keyboard_->GetDeviceState(sizeof(keys_), keys_);

	if (FAILED(hr)) {
		keyboard_->Acquire();
		keyboard_->GetDeviceState(sizeof(keys_), keys_);
	}

	if (mouse_) {
		hr = mouse_->Acquire();
		hr = mouse_->GetDeviceState(sizeof(mouseState_), &mouseState_);

		if (FAILED(hr)) {
			mouse_->Acquire();
			hr = mouse_->GetDeviceState(sizeof(mouseState_), &mouseState_);
		}

		if (SUCCEEDED(hr)) {
			mouseMoveX_ = mouseState_.lX;
			mouseMoveY_ = mouseState_.lY;
			mouseWheelDelta_ = mouseState_.lZ;
		}
	}

	XINPUT_STATE gamepadState{};
	if (XInputGetState(0, &gamepadState) == ERROR_SUCCESS) {
		isGamepadConnected_ = true;
		const XINPUT_GAMEPAD& gamepad = gamepadState.Gamepad;
		gamepadLeftStick_ = NormalizeGamepadStick(
		    gamepad.sThumbLX, gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
		gamepadRightStick_ = NormalizeGamepadStick(
		    gamepad.sThumbRX, gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
		gamepadButtons_ = gamepad.wButtons;
	}

	if (winApp_ && winApp_->GetHwnd()) {
		POINT cursorPosition{};
		if (GetCursorPos(&cursorPosition)) {
			ScreenToClient(winApp_->GetHwnd(), &cursorPosition);
			mouseClientPosition_ = cursorPosition;
		}

		RECT clientRect{};
		if (GetClientRect(winApp_->GetHwnd(), &clientRect)) {
			clientWidth_ = clientRect.right - clientRect.left;
			clientHeight_ = clientRect.bottom - clientRect.top;
			if (clientWidth_ <= 0) {
				clientWidth_ = 1;
			}
			if (clientHeight_ <= 0) {
				clientHeight_ = 1;
			}
		}
	}
}

bool Input::PushKey(BYTE keyNumber) { return keys_[keyNumber] & 0x80; }

bool Input::TriggerKey(BYTE keyNumber) { return (keys_[keyNumber] & 0x80) && !(previousKeys_[keyNumber] & 0x80); }

bool Input::ReleaseKey(BYTE keyNumber) { return !(keys_[keyNumber] & 0x80) && (previousKeys_[keyNumber] & 0x80); }

bool Input::TriggerGamepadButton(WORD buttonMask) const {
	return (gamepadButtons_ & buttonMask) != 0 && (previousGamepadButtons_ & buttonMask) == 0;
}

bool Input::TriggerGamepadLeft() const {
	return TriggerGamepadButton(XINPUT_GAMEPAD_DPAD_LEFT) || (gamepadLeftStick_.x < -0.5f && previousGamepadLeftStick_.x >= -0.5f);
}

bool Input::TriggerGamepadRight() const {
	return TriggerGamepadButton(XINPUT_GAMEPAD_DPAD_RIGHT) || (gamepadLeftStick_.x > 0.5f && previousGamepadLeftStick_.x <= 0.5f);
}

bool Input::TriggerGamepadUp() const {
	// ニュートラル側からしきい値を跨いだフレームだけtrueにし、倒しっぱなしの連続入力を防ぐ。
	return TriggerGamepadButton(XINPUT_GAMEPAD_DPAD_UP) ||
	       (gamepadLeftStick_.z > 0.5f && previousGamepadLeftStick_.z <= 0.5f);
}

bool Input::TriggerGamepadDown() const {
	// XInputの左スティックYは下方向が負値になる。
	return TriggerGamepadButton(XINPUT_GAMEPAD_DPAD_DOWN) ||
	       (gamepadLeftStick_.z < -0.5f && previousGamepadLeftStick_.z >= -0.5f);
}

bool Input::PushMouseButton(int32_t buttonIndex) const {
	if (buttonIndex < 0 || buttonIndex >= 8) {
		return false;
	}
	return (mouseState_.rgbButtons[buttonIndex] & 0x80) != 0;
}

bool Input::TriggerMouseButton(int32_t buttonIndex) const {
	if (buttonIndex < 0 || buttonIndex >= 8) {
		return false;
	}
	return (mouseState_.rgbButtons[buttonIndex] & 0x80) != 0 && (previousMouseState_.rgbButtons[buttonIndex] & 0x80) == 0;
}

} // namespace SVEngine
