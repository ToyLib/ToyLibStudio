#include "InputDevices.h"
#include "Input/InputPreview.h"
#include "InputBindings.h"
#include "InputRouter.h"

namespace toy {

InputPreview::InputPreview()
    : mDevices(std::make_unique<detail::InputDevices>()),
      mBindings(std::make_unique<detail::InputBindings>())
{
    mDevices->Initialize(nullptr, mState);
}

InputPreview::~InputPreview() = default;

bool InputPreview::Configure(const nlohmann::json& config)
{
    return mBindings->Configure(config);
}

void InputPreview::ProcessEvent(const SDL_Event& event)
{
    mDevices->ProcessEvent(event, mState);
}

const InputState& InputPreview::Sample()
{
    mDevices->Sample(mState, {});
    mBindings->Apply(mState);
    return mState;
}

std::string InputPreview::GamepadLabel(PadButton position) const
{
    return mBindings->GamepadLabel(position, mState.Gamepad);
}

std::string InputPreview::GamepadLabel(InputAction action) const
{
    return mBindings->GamepadLabel(ActionButton(action), mState.Gamepad);
}

void InputState::UpdateButtons(ButtonValues values)
{
    // 同じ軸の逆方向は相殺し、実スティックの操作中は両軸とも実機を優先する。
    const auto resolve = [&](Vector2 stick, Button up, Button down, Button left, Button right)
    {
        const auto value = [&](Button button) -> bool&
        {
            return values[static_cast<size_t>(button)];
        };
        if (stick.LengthSq() == 0.f)
        {
            stick = Vector2(float(value(right) - value(left)), float(value(up) - value(down)));
            if (stick.LengthSq() > 1.f)
            {
                stick.Normalize();
            }
        }

        // 閾値付近の揺れでメニューの押下が繰り返されないようにする。
        const auto active = [&](Button button, float amount)
        {
            constexpr float kPress = .5f;
            constexpr float kRelease = .35f;
            value(button) = amount >= (Down(button) ? kRelease : kPress);
        };
        active(up, stick.y);
        active(down, -stick.y);
        active(left, -stick.x);
        active(right, stick.x);
        return stick;
    };
    mLeftStick = resolve(Gamepad.LeftStick(), Button::LeftStickUp, Button::LeftStickDown,
                         Button::LeftStickLeft, Button::LeftStickRight);
    mRightStick = resolve(Gamepad.RightStick(), Button::RightStickUp, Button::RightStickDown,
                          Button::RightStickLeft, Button::RightStickRight);
    for (size_t i = 0; i < values.size(); ++i)
    {
        Advance(static_cast<Button>(i), values[i]);
    }
}

InputSystem::InputSystem() : mBindings(std::make_unique<detail::InputBindings>()) {}
InputSystem::~InputSystem() = default;

bool InputSystem::LoadButtonConfig(const std::string& defaults, const std::string& overrides)
{
    return mBindings->Load(defaults, overrides);
}

std::string InputSystem::ButtonLabel(Button button) const
{
    return mBindings->Label(button, mState);
}

std::string InputSystem::GamepadLabel(Button button) const
{
    return mBindings->GamepadLabel(button, mState.Gamepad);
}

void InputSystem::SetTextInputMode(bool enabled)
{
    if (enabled == mTextInputMode || !mDevices || !mDevices->Window())
    {
        return;
    }
    auto* window = mDevices->Window();
    if (enabled ? SDL_StartTextInput(window) : SDL_StopTextInput(window))
    {
        mTextInputMode = enabled;
    }
}

namespace detail {

void InputRouter::Initialize(SDL_Window* window)
{
    Shutdown();
    mInput.mDevices = std::make_unique<InputDevices>();
    mInput.mDevices->Initialize(window, mInput.mState);
    if (window)
    {
        SDL_StopTextInput(window);
    }
}

void InputRouter::Shutdown()
{
    mInput.SetTextInputMode(false);
    mInput.mDevices.reset();
    mInput.mState = {};
    mInput.mCapture = {};
    mInput.mTextInputMode = false;
}

void InputRouter::BeginFrame()
{
    auto& mouse = mInput.mState.Mouse;
    mouse.mDelta = Vector2::Zero;
    mouse.mWheelDelta = Vector2::Zero;
}

void InputRouter::ProcessEvent(const SDL_Event& event)
{
    if (mInput.mDevices)
    {
        mInput.mDevices->ProcessEvent(event, mInput.mState);
    }
}

const InputState& InputRouter::Update(InputCapture capture)
{
    auto& state = mInput.mState;
    if (!mInput.mDevices)
    {
        return state;
    }
    auto* window = SDL_GetKeyboardFocus();
    capture.text = capture.text || mInput.IsTextInputMode() || (window && SDL_TextInputActive(window));
    capture.keyboard |= capture.auxiliary || capture.text;
    capture.mouse |= capture.auxiliary;
    mInput.mCapture = capture;
    mInput.mDevices->Sample(state, capture);
    mInput.mBindings->Apply(state);

    // パッドの現在値は診断に残す。別窓にフォーカスがある間、ゲームへは開閉キーだけを渡す。
    if (!capture.auxiliary)
    {
        return state;
    }
    mTools.mShortcutShift = state.ShortcutShift();
    for (const auto& binding : shortcut::All)
    {
        if (!binding.auxiliary)
        {
            continue;
        }
        const auto key = binding.key;
        const auto i = static_cast<size_t>(key);
        mTools.Keyboard.mValues[i] = state.Keyboard.State(key);
    }
    return mTools;
}

} // namespace detail
} // namespace toy
