#include "InputDevices.h"
#include "Input/InputPreview.h"
#include "InputFilter.h"
#include "InputRouter.h"
#include <algorithm>

namespace toy
{
namespace
{
constexpr SDL_Scancode kKeys[] = {
    SDL_SCANCODE_A, SDL_SCANCODE_B, SDL_SCANCODE_C, SDL_SCANCODE_D,
    SDL_SCANCODE_E, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H,
    SDL_SCANCODE_I, SDL_SCANCODE_J, SDL_SCANCODE_K, SDL_SCANCODE_L,
    SDL_SCANCODE_M, SDL_SCANCODE_N, SDL_SCANCODE_O, SDL_SCANCODE_P,
    SDL_SCANCODE_Q, SDL_SCANCODE_R, SDL_SCANCODE_S, SDL_SCANCODE_T,
    SDL_SCANCODE_U, SDL_SCANCODE_V, SDL_SCANCODE_W, SDL_SCANCODE_X,
    SDL_SCANCODE_Y, SDL_SCANCODE_Z, SDL_SCANCODE_0, SDL_SCANCODE_1,
    SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
    SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9,
    SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4,
    SDL_SCANCODE_F5, SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8,
    SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_F11, SDL_SCANCODE_F12,
    SDL_SCANCODE_SPACE, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_RETURN, SDL_SCANCODE_TAB,
    SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_LCTRL,
    SDL_SCANCODE_RCTRL, SDL_SCANCODE_LALT, SDL_SCANCODE_RALT, SDL_SCANCODE_LGUI,
    SDL_SCANCODE_RGUI, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT,
    SDL_SCANCODE_RIGHT, SDL_SCANCODE_MINUS, SDL_SCANCODE_EQUALS, SDL_SCANCODE_COMMA,
    SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH, SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_SEMICOLON,
    SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_GRAVE,
    SDL_SCANCODE_DELETE, SDL_SCANCODE_INSERT, SDL_SCANCODE_HOME, SDL_SCANCODE_END,
    SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN, SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_KP_0,
    SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4,
    SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8,
    SDL_SCANCODE_KP_9,
};
static_assert(std::size(kKeys) == static_cast<size_t>(Key::Count));

constexpr SDL_GamepadButton kButtons[] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_GUIDE,
    SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK,
    SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_DPAD_UP,
    SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT,
    SDL_GAMEPAD_BUTTON_MISC1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1,
    SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2, SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, SDL_GAMEPAD_BUTTON_TOUCHPAD,
};
static_assert(std::size(kButtons) == static_cast<size_t>(PadButton::Count));

const char* FaceLabel(SDL_GamepadButtonLabel label)
{
    switch (label)
    {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "×";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "○";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "□";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "△";
    default: return nullptr;
    }
}
} // namespace

std::string GamepadState::Label(PadButton button) const
{
    const auto index = static_cast<size_t>(button);
    if (index < mFaceLabels.size())
    {
        constexpr const char* kPositions[] = {"↓", "→", "←", "↑"};
        return mFaceLabels[index] ? mFaceLabels[index] : kPositions[index];
    }
    switch (button)
    {
    case PadButton::DPadUp: return "↑";
    case PadButton::DPadDown: return "↓";
    case PadButton::DPadLeft: return "←";
    case PadButton::DPadRight: return "→";
    case PadButton::LeftStick: return "L3";
    case PadButton::RightStick: return "R3";
    default: return InputName(button);
    }
}

Key InputPreview::PressedKey(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
    {
        return Key::Count;
    }
    return static_cast<Key>(std::find(std::begin(kKeys), std::end(kKeys), event.key.scancode) - kKeys);
}

PadButton InputPreview::PressedButton(const SDL_Event& event)
{
    if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN)
    {
        return PadButton::Count;
    }
    return static_cast<PadButton>(std::find(std::begin(kButtons), std::end(kButtons), event.gbutton.button) - kButtons);
}
} // namespace toy

namespace toy::detail {

void InputDevices::OpenPad()
{
    int count = 0;
    auto* ids = SDL_GetGamepads(&count);
    for (int i = 0; ids && i < count && !mGamepad; ++i)
    {
        mGamepad = SDL_OpenGamepad(ids[i]);
    }
    SDL_free(ids);
    if (mGamepad)
    {
        if (const auto* name = SDL_GetGamepadName(mGamepad))
        {
            mName = name;
        }
    }
}

void InputDevices::ClosePad()
{
    if (mGamepad)
    {
        SDL_CloseGamepad(mGamepad);
    }
    mGamepad = nullptr;
    mName.clear();
}

void InputDevices::Initialize(SDL_Window* window, InputState& state)
{
    mWindow = window;
    mWindowId = window ? SDL_GetWindowID(window) : 0;
    if (window && SDL_GetMouseFocus() == window)
    {
        auto& pos = state.Mouse.mPosition;
        mButtons = SDL_GetMouseState(&pos.x, &pos.y);
        mBlockedMouse = mButtons;
    }
    OpenPad();
    state.Gamepad.mConnected = mGamepad != nullptr;
}

namespace {

SDL_MouseButtonFlags MouseButtonMask(Uint8 button)
{
    return button >= 1 && button <= 5 ? SDL_BUTTON_MASK(button) : 0;
}

} // namespace

void InputDevices::ProcessEvent(const SDL_Event& event, InputState& state)
{
    if (event.type == SDL_EVENT_GAMEPAD_REMOVED && mGamepad &&
        event.gdevice.which == SDL_GetGamepadID(mGamepad))
    {
        ClosePad();
        OpenPad();
    }
    if (event.type == SDL_EVENT_GAMEPAD_ADDED && !mGamepad)
    {
        OpenPad();
    }

    if (mWindowId == 0)
    {
        return;
    }

    auto& mouse = state.Mouse;
    switch (event.type)
    {
        case SDL_EVENT_MOUSE_MOTION:
            if (event.motion.windowID == mWindowId)
            {
                mouse.mPosition = Vector2(event.motion.x, event.motion.y);
                mouse.mDelta += Vector2(event.motion.xrel, event.motion.yrel);
            }
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (event.button.windowID == mWindowId)
            {
                mouse.mPosition = Vector2(event.button.x, event.button.y);
                const auto mask = MouseButtonMask(event.button.button);
                if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                {
                    mButtons |= mask;
                }
                else
                {
                    mButtons &= ~mask;
                    mBlockedMouse &= ~mask;
                }
            }
            break;

        case SDL_EVENT_MOUSE_WHEEL:
            if (event.wheel.windowID == mWindowId)
            {
                const float direction = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
                mouse.mPosition = Vector2(event.wheel.mouse_x, event.wheel.mouse_y);
                mouse.mWheelDelta += Vector2(event.wheel.x * direction, event.wheel.y * direction);
            }
            break;

        case SDL_EVENT_WINDOW_FOCUS_LOST:
            if (event.window.windowID == mWindowId)
            {
                mButtons = mBlockedMouse = 0;
                mouse.mDelta = Vector2::Zero;
                mouse.mWheelDelta = Vector2::Zero;
            }
            break;

        default:
            break;
    }
}

void InputDevices::SampleKeyboard(InputState& state, const bool* down, InputCapture capture)
{
    state.mShortcutShift = down[SDL_SCANCODE_LSHIFT] || down[SDL_SCANCODE_RSHIFT];
    for (size_t i = 0; i < std::size(kKeys); ++i)
    {
        const auto key = static_cast<Key>(i);
        // 別窓から戻るとき、入力中だった文字を新たな押下にしない。
        if (!down[kKeys[i]])
        {
            mBlockedKeys[i] = false;
        }
        else if (capture.keyboard && !shortcut::IsAuxiliary(key))
        {
            mBlockedKeys[i] = true;
        }
        state.Keyboard.Advance(key, down[kKeys[i]] && !mBlockedKeys[i]);
        if (state.Keyboard.Pressed(key))
        {
            state.mUsingGamepad = false;
        }
    }
}

void InputDevices::Sample(InputState& state, InputCapture capture)
{
    SampleKeyboard(state, SDL_GetKeyboardState(nullptr), capture);
    if (capture.mouse)
    {
        mBlockedMouse |= mButtons;
        state.Mouse = {};
    }
    mBlockedMouse &= mButtons;
    for (int i = 0; i < static_cast<int>(MouseButton::Count); ++i)
    {
        state.Mouse.Advance(static_cast<MouseButton>(i), (mButtons & ~mBlockedMouse & SDL_BUTTON_MASK(i + 1)) != 0);
    }

    auto& pad = state.Gamepad;
    pad.mConnected = mGamepad != nullptr;
    pad.mName = mName;
    if (!mGamepad)
    {
        state.mUsingGamepad = false;
    }
    const auto type = mGamepad ? SDL_GetGamepadType(mGamepad) : SDL_GAMEPAD_TYPE_UNKNOWN;
    for (size_t i = 0; i < pad.mFaceLabels.size(); ++i)
    {
        pad.mFaceLabels[i] = type != SDL_GAMEPAD_TYPE_UNKNOWN ? FaceLabel(SDL_GetGamepadButtonLabel(mGamepad, kButtons[i])) : nullptr;
    }
    for (size_t i = 0; i < std::size(kButtons); ++i)
    {
        const auto button = static_cast<PadButton>(i);
        pad.Advance(button, mGamepad && SDL_GetGamepadButton(mGamepad, kButtons[i]));
        if (pad.Pressed(button))
        {
            state.mUsingGamepad = true;
        }
    }
    const auto axis = [&](SDL_GamepadAxis code) -> int {
        return mGamepad ? SDL_GetGamepadAxis(mGamepad, code) : 0;
    };
    // 押しっぱなしや微小な揺れで案内表示が戻らないよう、倒し始めだけを見る。
    const auto left = pad.mLeft;
    const auto right = pad.mRight;
    const float lt = pad.mLT;
    const float rt = pad.mRT;
    pad.mLT = FilterTrigger(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
    pad.mRT = FilterTrigger(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    pad.mLeft = FilterStick(axis(SDL_GAMEPAD_AXIS_LEFTX), -axis(SDL_GAMEPAD_AXIS_LEFTY));
    pad.mRight = FilterStick(axis(SDL_GAMEPAD_AXIS_RIGHTX), -axis(SDL_GAMEPAD_AXIS_RIGHTY));
    if ((left.LengthSq() <= .16f && pad.mLeft.LengthSq() > .16f) ||
        (right.LengthSq() <= .16f && pad.mRight.LengthSq() > .16f) ||
        (lt < .5f && pad.mLT >= .5f) || (rt < .5f && pad.mRT >= .5f))
    {
        state.mUsingGamepad = true;
    }
}

} // namespace toy::detail
