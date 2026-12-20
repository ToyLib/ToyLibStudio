#include "InputDevices.h"
#include "InputBindings.h"
#include "InputRouter.h"

namespace toy {

InputSystem::InputSystem() : mBindings(std::make_unique<detail::InputBindings>()) {}
InputSystem::~InputSystem() = default;

bool InputSystem::LoadButtonConfig(const std::string& defaults, const std::string& overrides)
{
    return mBindings->Load(defaults, overrides);
}

std::string InputSystem::ButtonLabel(Button button) const
{
    return mBindings->Label(button);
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
    for (int i = 0; i < static_cast<int>(Button::Count); ++i)
    {
        const auto button = static_cast<Button>(i);
        state.Advance(button, mInput.mBindings->Down(state, button));
    }

    // パッドの現在値は診断に残す。別窓にフォーカスがある間、ゲームへは開閉キーだけを渡す。
    if (!capture.auxiliary)
    {
        return state;
    }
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
