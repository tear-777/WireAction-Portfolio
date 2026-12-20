#pragma once

#include <array>
#include <Windows.h>
#include <Xinput.h>

class Input
{
public:
    // Shared tuning survives input resets (focus/display changes).
    inline static float moveDeadzone = .22f;
    inline static float lookDeadzone = .18f;
    inline static float lookExponent = 1.6f;
    inline static float triggerPress = .18f;
    inline static float triggerRelease = .08f;
    inline static float verticalIntentThreshold = .3f;
    inline static float verticalIntentReleaseRatio = .7333333f;
    float GetFlightVerticalIntent() const;
    void Reset();
    static void RequestRunEnd() { s_runEndRequested=true; }
    static bool ConsumeRunEnd() { const bool value=s_runEndRequested;s_runEndRequested=false;return value; }
    void Update();
    void ApplyUICapture(bool mouse, bool keyboard);
    float GetMoveX() const;
    float GetStickMoveX() const { return m_moveX; }
    float GetMoveY() const;
    float GetLookX() const { return m_lookX; }
    float GetLookY() const { return m_lookY; }
    bool IsCameraControlActive() const { return m_mouseCaptured || m_lookX != 0 || m_lookY != 0; }
    bool IsGamepadConnected() const { return m_gamepadConnected; }
    bool UsesGamepadPrompts() const { return m_promptDevice == PromptDevice::Gamepad; }


    bool IsKeyDown(int keyCode) const;
    bool IsKeyPressed(int keyCode) const;
    bool IsKeyReleased(int keyCode) const;

    // Win32 wheel events accumulate until the next game frame.
    static void AddMouseWheelDelta(int delta);
    static void ClearPendingMouseWheel();
    int GetMouseWheelSteps() const { return m_mouseWheelSteps; }

    int GetMouseDeltaX() const;
    int GetMouseDeltaY() const;

    // マウスカーソルの固定状態を変更
    void SetMouseCaptured(bool captured);

    bool IsMouseCaptured() const;

private:
#ifdef _DEBUG
    friend class InputTestAccess;
#endif
    void PollGamepad();
    void ApplyGamepad(const XINPUT_STATE* state);
    static constexpr int KeyCount = 256;
    int m_gamepadIndex = -1;
    bool m_gamepadConnected = false, m_gamepadArmed = false, m_padMoveOwnedByUI = false, m_padLookOwnedByUI = false;
    // Keep the last device through scene resets until the next hardware sample.
    enum class PromptDevice { Automatic, KeyboardMouse, Gamepad };
    PromptDevice m_promptDevice = PromptDevice::Automatic;
    POINT m_promptMouseOrigin{};
    int m_padVerticalIntent = 0;
    WORD m_previousPadButtons = 0;
    bool m_leftTriggerHeld = false, m_rightTriggerHeld = false;
    std::array<bool, KeyCount> m_padKeys{}, m_uiOwnedPadKeys{};
    int m_padWheelSteps = 0;
    float m_moveX = 0, m_moveY = 0, m_lookX = 0, m_lookY = 0;


    POINT GetWindowCenterScreen() const;

    std::array<bool, KeyCount> m_currentKeys{};
    std::array<bool, KeyCount> m_previousKeys{};
    std::array<bool, KeyCount> m_physicalKeys{};
    std::array<bool, KeyCount> m_uiOwnedKeys{};

    POINT m_previousMousePosition{};
    POINT m_currentMousePosition{};

    inline static int s_pendingMouseWheel = 0;
    inline static bool s_runEndRequested=false;
    int m_mouseWheelSteps = 0;
    int m_mouseDeltaX = 0;
    int m_mouseDeltaY = 0;

    bool m_mouseCaptured = false;
};
