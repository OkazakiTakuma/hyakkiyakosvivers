#pragma once
#include <cstdint>
#include "WinApp.h"
#include <Windows.h>
#include <wrl.h>
#include "Vector.h"
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

namespace SVEngine {

class Input {
public:
	/// <summary>
	/// 共有インスタンスを取得します。
	/// </summary>
	static Input* GetInstance();

	~Input() = default;

	/// <summary>
	/// 必要なリソースを準備し、オブジェクトを初期化します。
	/// </summary>
	/// <param name="winApp">ウィンドウ管理オブジェクトを指定します。</param>
	void Initialize(WinApp* winApp);
	/// <summary>
	/// 毎フレームの状態更新を行います。
	/// </summary>
	void Update();

	bool PushKey(BYTE keyNumber);
	bool TriggerKey(BYTE keyNumber);
	bool ReleaseKey(BYTE keyNumber);
	LONG GetMouseWheelDelta() const { return mouseWheelDelta_; }
	LONG GetMouseMoveX() const { return mouseMoveX_; }
	LONG GetMouseMoveY() const { return mouseMoveY_; }
	bool PushMouseButton(int32_t buttonIndex) const;
	bool TriggerMouseButton(int32_t buttonIndex) const;
	LONG GetMouseClientX() const { return mouseClientPosition_.x; }
	LONG GetMouseClientY() const { return mouseClientPosition_.y; }
	LONG GetClientWidth() const { return clientWidth_; }
	LONG GetClientHeight() const { return clientHeight_; }
	bool IsGamepadConnected() const { return isGamepadConnected_; }
	Vector3 GetGamepadLeftStick() const { return gamepadLeftStick_; }
	Vector3 GetGamepadRightStick() const { return gamepadRightStick_; }
	bool TriggerGamepadButton(WORD buttonMask) const;
	bool TriggerGamepadLeft() const;
	bool TriggerGamepadRight() const;
	/// <summary>十字キー上、または左スティックを上へ倒した瞬間を返します。</summary>
	bool TriggerGamepadUp() const;
	/// <summary>十字キー下、または左スティックを下へ倒した瞬間を返します。</summary>
	bool TriggerGamepadDown() const;

private:
	Input() = default;

	Input(const Input&) = delete;
	Input& operator=(const Input&) = delete;

    template<class T> using ComPtr = Microsoft::WRL::ComPtr<T>;

private:
	ComPtr<IDirectInputDevice8> keyboard_;
	ComPtr<IDirectInputDevice8> mouse_;
	ComPtr<IDirectInput8> directInput_;
	BYTE keys_[256] = {};
	BYTE previousKeys_[256] = {};
	DIMOUSESTATE2 mouseState_ = {};
	DIMOUSESTATE2 previousMouseState_ = {};
	LONG mouseWheelDelta_ = 0;
	LONG mouseMoveX_ = 0;
	LONG mouseMoveY_ = 0;
	POINT mouseClientPosition_ = {};
	LONG clientWidth_ = 1;
	LONG clientHeight_ = 1;
	bool isGamepadConnected_ = false;
	Vector3 gamepadLeftStick_{0.0f, 0.0f, 0.0f};
	Vector3 previousGamepadLeftStick_{0.0f, 0.0f, 0.0f};
	Vector3 gamepadRightStick_{0.0f, 0.0f, 0.0f};
	WORD gamepadButtons_ = 0;
	WORD previousGamepadButtons_ = 0;

	WinApp* winApp_ = nullptr;
};

} // namespace SVEngine
