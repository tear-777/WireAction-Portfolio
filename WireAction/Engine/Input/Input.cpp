#include "Input.h"
#include <algorithm>
#include <cmath>

#include "../Core/Application.h"

void Input::AddMouseWheelDelta(int delta)
{
    s_pendingMouseWheel = std::clamp(s_pendingMouseWheel + delta, -12000, 12000);
}

void Input::ClearPendingMouseWheel()
{
    s_pendingMouseWheel = 0;
}

void Input::Reset()
{
    s_runEndRequested=false;
    ClearPendingMouseWheel();
    m_gamepadIndex = -1; m_gamepadConnected = m_gamepadArmed = m_padMoveOwnedByUI = m_padLookOwnedByUI = false;
    m_previousPadButtons = 0;
    m_leftTriggerHeld = m_rightTriggerHeld = false; m_padVerticalIntent=0;
    m_padKeys.fill(false); m_uiOwnedPadKeys.fill(false); m_padWheelSteps=0;
    m_moveX = m_moveY = m_lookX = m_lookY = 0;
    m_mouseWheelSteps = 0;
    m_currentKeys.fill(false);
    m_previousKeys.fill(false);
    m_physicalKeys.fill(false);
    m_uiOwnedKeys.fill(false);

    GetCursorPos(&m_currentMousePosition);
    m_promptMouseOrigin = m_currentMousePosition;

    m_previousMousePosition =
        m_currentMousePosition;

    m_mouseDeltaX = 0;
    m_mouseDeltaY = 0;
    m_mouseCaptured = false;
}

void Input::Update()
{
    m_mouseWheelSteps = 0;
    // ウィンドウが選択されていなければ入力を解除
    if (GetForegroundWindow() != Application::GetWindow())
    {
        if (m_mouseCaptured)
        {
            SetMouseCaptured(false);
        }

        m_gamepadArmed = false;
        m_leftTriggerHeld = m_rightTriggerHeld = false; m_padVerticalIntent=0;
        m_previousPadButtons = 0;
        m_padKeys.fill(false); m_uiOwnedPadKeys.fill(false); m_padWheelSteps=0;
        m_moveX = m_moveY = m_lookX = m_lookY = 0;
        ClearPendingMouseWheel();
        m_currentKeys.fill(false);
        m_previousKeys.fill(false);
        m_physicalKeys.fill(false);
        m_uiOwnedKeys.fill(false);

        m_mouseDeltaX = 0;
        m_mouseDeltaY = 0;
        GetCursorPos(&m_promptMouseOrigin);

        return;
    }

    m_mouseWheelSteps = s_pendingMouseWheel / WHEEL_DELTA;
    s_pendingMouseWheel %= WHEEL_DELTA; // Preserve high-resolution wheel fractions.
    m_previousKeys = m_currentKeys;
    bool keyboardOrMousePressed = m_mouseWheelSteps != 0;

    for (int keyCode = 0;
        keyCode < KeyCount;
        ++keyCode)
    {
        m_currentKeys[keyCode] =
            (GetAsyncKeyState(keyCode) & 0x8000) != 0;
        if (m_currentKeys[keyCode] && !m_physicalKeys[keyCode] &&
            (keyCode < VK_GAMEPAD_A || keyCode > VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT))
            keyboardOrMousePressed = true;
        m_physicalKeys[keyCode] = m_currentKeys[keyCode];
    }

    if (m_mouseCaptured)
    {
        POINT currentPosition{};
        GetCursorPos(&currentPosition);

        const POINT center =
            GetWindowCenterScreen();

        m_mouseDeltaX =
            currentPosition.x - center.x;

        m_mouseDeltaY =
            currentPosition.y - center.y;

        // 毎フレーム中央へ戻す
        SetCursorPos(
            center.x,
            center.y);

        m_currentMousePosition = center;
        m_previousMousePosition = center;
    }
    else
    {
        m_previousMousePosition =
            m_currentMousePosition;

        GetCursorPos(&m_currentMousePosition);

        m_mouseDeltaX =
            m_currentMousePosition.x -
            m_previousMousePosition.x;

        m_mouseDeltaY =
            m_currentMousePosition.y -
            m_previousMousePosition.y;
    }

    // Compare with the last pad action so slow mouse movement still counts.
    const bool mouseMoved = !m_mouseCaptured &&
        (std::abs(m_currentMousePosition.x - m_promptMouseOrigin.x) >= 4 ||
         std::abs(m_currentMousePosition.y - m_promptMouseOrigin.y) >= 4);
    if (keyboardOrMousePressed || mouseMoved)
        m_promptDevice = PromptDevice::KeyboardMouse;
    PollGamepad();
}

void Input::ApplyUICapture(bool mouse, bool keyboard)
{
    if (mouse || keyboard)
    {
        m_padMoveOwnedByUI = m_padMoveOwnedByUI || m_moveX!=0 || m_moveY!=0;
        m_padLookOwnedByUI = m_padLookOwnedByUI || m_lookX!=0 || m_lookY!=0;
        m_padVerticalIntent=0;
        m_moveX = m_moveY = m_lookX = m_lookY = 0;
    }
    for (int key = 0; key < KeyCount; ++key)
    {
        const bool mouseButton = key == VK_LBUTTON || key == VK_RBUTTON ||
            key == VK_MBUTTON || key == VK_XBUTTON1 || key == VK_XBUTTON2;
        if (!m_physicalKeys[key]) m_uiOwnedKeys[key] = false;
        else if (mouseButton ? mouse : keyboard) m_uiOwnedKeys[key] = true;
        // Keyboard/mouse and gamepad ownership are independent, even for the same action.
        if (!m_padKeys[key]) m_uiOwnedPadKeys[key] = false;
        else if (mouse || keyboard) m_uiOwnedPadKeys[key] = true;
        m_currentKeys[key] = (m_physicalKeys[key] && !m_uiOwnedKeys[key]) ||
            (m_padKeys[key] && !m_uiOwnedPadKeys[key]);
    }
    if (mouse || keyboard) { m_mouseWheelSteps -= m_padWheelSteps; m_padWheelSteps=0; }
    if (mouse)
    {
        m_mouseDeltaX = m_mouseDeltaY = m_mouseWheelSteps = 0;
        ClearPendingMouseWheel();
    }
}

bool Input::IsKeyDown(int keyCode) const
{
    if (keyCode < 0 || keyCode >= KeyCount)
    {
        return false;
    }

    return m_currentKeys[keyCode];
}

bool Input::IsKeyPressed(int keyCode) const
{
    if (keyCode < 0 || keyCode >= KeyCount)
    {
        return false;
    }

    return
        m_currentKeys[keyCode] &&
        !m_previousKeys[keyCode];
}

bool Input::IsKeyReleased(int keyCode) const
{
    if (keyCode < 0 || keyCode >= KeyCount)
    {
        return false;
    }

    return
        !m_currentKeys[keyCode] &&
        m_previousKeys[keyCode];
}

int Input::GetMouseDeltaX() const
{
    return m_mouseDeltaX;
}

int Input::GetMouseDeltaY() const
{
    return m_mouseDeltaY;
}

void Input::SetMouseCaptured(bool captured)
{
    if (m_mouseCaptured == captured)
    {
        return;
    }

    m_mouseCaptured = captured;

    if (captured)
    {
        const POINT center =
            GetWindowCenterScreen();

        SetCursorPos(
            center.x,
            center.y);

        m_currentMousePosition = center;
        m_previousMousePosition = center;

        m_mouseDeltaX = 0;
        m_mouseDeltaY = 0;

        // マウス入力をウィンドウで取得
        SetCapture(
            Application::GetWindow());

        // カーソルを確実に非表示にする
        while (ShowCursor(FALSE) >= 0)
        {
        }
    }
    else
    {
        // マウス入力の取得を解除
        ReleaseCapture();

        // カーソルの移動範囲制限を解除
        ClipCursor(nullptr);

        // カーソルを確実に表示する
        while (ShowCursor(TRUE) < 0)
        {
        }

        GetCursorPos(
            &m_currentMousePosition);

        m_previousMousePosition =
            m_currentMousePosition;

        m_mouseDeltaX = 0;
        m_mouseDeltaY = 0;
    }
}

bool Input::IsMouseCaptured() const
{
    return m_mouseCaptured;
}

POINT Input::GetWindowCenterScreen() const
{
    RECT clientRectangle{};

    GetClientRect(
        Application::GetWindow(),
        &clientRectangle);

    POINT center
    {
        (clientRectangle.right -
         clientRectangle.left) / 2,

        (clientRectangle.bottom -
         clientRectangle.top) / 2
    };

    ClientToScreen(
        Application::GetWindow(),
        &center);

    return center;
}

namespace
{
    void Stick(SHORT rawX, SHORT rawY, float deadzone, float& x, float& y)
    {
        const float dx=rawX/32768.f, dy=rawY/32768.f;
        const float length=std::hypot(dx,dy);
        if(length<=deadzone) { x=y=0; return; }
        const float scale=std::clamp((length-deadzone)/(1-deadzone),0.f,1.f)/length;
        x=dx*scale; y=dy*scale;
    }
}

void Input::PollGamepad()
{
    using GetState = DWORD(WINAPI*)(DWORD,XINPUT_STATE*);
    static const auto getState=[]() -> GetState {
        const auto module=LoadLibraryExW(L"xinput1_4.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module ? reinterpret_cast<GetState>(GetProcAddress(module,"XInputGetState")) : nullptr;
    }();
    XINPUT_STATE state{};
    if(getState && m_gamepadIndex>=0 && getState(m_gamepadIndex,&state)==ERROR_SUCCESS)
    { ApplyGamepad(&state); return; }
    if(m_gamepadIndex>=0) { m_gamepadIndex=-1; ApplyGamepad(nullptr); }
    if(getState) for(DWORD i=0;i<XUSER_MAX_COUNT;++i)
        if(getState(i,&state)==ERROR_SUCCESS) { m_gamepadIndex=int(i); ApplyGamepad(&state); return; }
    ApplyGamepad(nullptr);
}

void Input::ApplyGamepad(const XINPUT_STATE* state)
{
    const float previousMoveX = m_moveX, previousMoveY = m_moveY;
    const float previousLookX = m_lookX, previousLookY = m_lookY;
    m_moveX=m_moveY=m_lookX=m_lookY=0;
    m_padKeys.fill(false); m_padWheelSteps=0;
    m_gamepadConnected=state!=nullptr;
    if (!state)
    {
        if (m_promptDevice == PromptDevice::Gamepad)
            m_promptDevice = PromptDevice::Automatic;
        m_leftTriggerHeld = m_rightTriggerHeld = false;
        m_padVerticalIntent = 0;
        m_gamepadArmed = false;
        m_previousPadButtons = 0;
        m_padMoveOwnedByUI = m_padLookOwnedByUI = false;
        return;
    }
    if (m_promptDevice == PromptDevice::Automatic)
        m_promptDevice = PromptDevice::Gamepad;
    const auto& p=state->Gamepad;
    float mx,my,lx,ly;
    Stick(p.sThumbLX,p.sThumbLY,std::clamp(moveDeadzone,.05f,.4f),mx,my);
    Stick(p.sThumbRX,p.sThumbRY,std::clamp(lookDeadzone,.05f,.4f),lx,ly);
    const float magnitude=std::hypot(lx,ly);
    if(magnitude>0) {
        const float scale=std::pow(magnitude,std::clamp(lookExponent,1.f,3.f)-1.f);
        lx*=scale; ly*=scale;
    }
    const float press=std::clamp(triggerPress,.15f,.5f);
    const float release=std::clamp(triggerRelease,.01f,.14f);
    const bool neutral=mx==0 && my==0 && lx==0 && ly==0 && p.wButtons==0 &&
        p.bLeftTrigger/255.f<=release && p.bRightTrigger/255.f<=release;
    // Reconnect / refocus must not resume a held attack or tether unexpectedly.
    if(!m_gamepadArmed) { m_leftTriggerHeld=m_rightTriggerHeld=false; m_padVerticalIntent=0; m_gamepadArmed=neutral; m_previousPadButtons=p.wButtons; return; }
    if(mx==0 && my==0) m_padMoveOwnedByUI=false;
    if(lx==0 && ly==0) m_padLookOwnedByUI=false;
    if(!m_padMoveOwnedByUI) { m_moveX=mx;m_moveY=my; }
    if(!m_padLookOwnedByUI) { m_lookX=lx;m_lookY=ly; }
    const float intentPress=std::clamp(verticalIntentThreshold,.15f,.6f);
    const float intentRelease=intentPress*std::clamp(verticalIntentReleaseRatio,.1f,.9f);
    if(m_moveY>=intentPress) m_padVerticalIntent=1;
    else if(m_moveY<=-intentPress) m_padVerticalIntent=-1;
    else if(m_moveY*m_padVerticalIntent<=intentRelease) m_padVerticalIntent=0;
    auto button=[&](int key,WORD mask) { m_padKeys[key]=(p.wButtons&mask)!=0; };
    button(VK_F10,XINPUT_GAMEPAD_START);
    button(VK_SPACE,XINPUT_GAMEPAD_A);button('F',XINPUT_GAMEPAD_X);button(VK_TAB,XINPUT_GAMEPAD_Y);
    button(VK_GAMEPAD_B,XINPUT_GAMEPAD_B);
    button(VK_GAMEPAD_DPAD_UP,XINPUT_GAMEPAD_DPAD_UP);
    button(VK_GAMEPAD_DPAD_DOWN,XINPUT_GAMEPAD_DPAD_DOWN);
    button(VK_SHIFT,XINPUT_GAMEPAD_LEFT_SHOULDER);button('Q',XINPUT_GAMEPAD_DPAD_LEFT);button('E',XINPUT_GAMEPAD_RIGHT_SHOULDER);
    const bool hadRightTrigger = m_rightTriggerHeld, hadLeftTrigger = m_leftTriggerHeld;
    m_rightTriggerHeld=p.bRightTrigger/255.f > (m_rightTriggerHeld ? release : press);
    m_leftTriggerHeld=p.bLeftTrigger/255.f > (m_leftTriggerHeld ? release : press);
    m_padKeys[VK_LBUTTON]=m_rightTriggerHeld;
    m_padKeys[VK_GAMEPAD_LEFT_TRIGGER]=m_leftTriggerHeld;
    const auto pressed=WORD(p.wButtons & ~m_previousPadButtons);
    // Held sticks and triggers must not steal the prompts back from the keyboard.
    const auto tilted = [](float before, float now) {
        return (now > .5f && before <= .5f) || (now < -.5f && before >= -.5f);
    };
    if (pressed || (m_rightTriggerHeld && !hadRightTrigger) || (m_leftTriggerHeld && !hadLeftTrigger) ||
        tilted(previousMoveX, m_moveX) || tilted(previousMoveY, m_moveY) ||
        tilted(previousLookX, m_lookX) || tilted(previousLookY, m_lookY))
    {
        m_promptDevice = PromptDevice::Gamepad;
        m_promptMouseOrigin = m_currentMousePosition;
    }
    if(pressed & XINPUT_GAMEPAD_DPAD_UP) ++m_padWheelSteps;
    if(pressed & XINPUT_GAMEPAD_DPAD_DOWN) --m_padWheelSteps;
    m_mouseWheelSteps+=m_padWheelSteps;
    for(int key=0;key<KeyCount;++key) m_currentKeys[key]=m_currentKeys[key] || m_padKeys[key];
    m_previousPadButtons=p.wButtons;
}

float Input::GetMoveX() const
{ return std::clamp(float(IsKeyDown('D'))-float(IsKeyDown('A'))+m_moveX,-1.f,1.f); }
float Input::GetMoveY() const
{ return std::clamp(float(IsKeyDown('W'))-float(IsKeyDown('S'))+m_moveY,-1.f,1.f); }

float Input::GetFlightVerticalIntent() const
{
    // Shared assist intent; continuous steering still uses GetMoveY().
    const float keyboard=float(IsKeyDown('W'))-float(IsKeyDown('S'));
    const float pad=float(m_padVerticalIntent);
    return std::clamp(keyboard+pad,-1.f,1.f);
}
