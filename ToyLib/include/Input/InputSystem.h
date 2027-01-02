#pragma once
#include <initializer_list>
#include "Utils/MathUtil.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>

namespace toy {
namespace detail { class InputDevices; class InputBindings; class InputRouter; }

// 押したフレームは Pressed、押し続けている間は Held、離したフレームは Released。
// 単発の決定操作には Pressed()、押している間の移動には Down() を使う。
enum class ButtonState : uint8_t { Idle, Pressed, Held, Released };

// 論理ボタン。スティックの方向と押し込み、十字キーは独立して扱う。
enum class Button : uint8_t
{
    South, East, West, North, L1, L2, R1, R2,
    Start, Select, DPadUp, DPadDown, DPadLeft, DPadRight,
    LeftStickUp, LeftStickDown, LeftStickLeft, LeftStickRight,
    RightStickUp, RightStickDown, RightStickLeft, RightStickRight,
    L3, R3, Confirm, Cancel,
    Count
};

// UI 操作も HUD と Lua の論理ボタン一覧に含め、押下履歴を共有する。
enum class InputAction : uint8_t { Confirm, Cancel };

constexpr Button ActionButton(InputAction action)
{
    return action == InputAction::Confirm ? Button::Confirm : Button::Cancel;
}

enum class Key : uint8_t
{
    A, B, C, D, E, F, G, H,
    I, J, K, L, M, N, O, P,
    Q, R, S, T, U, V, W, X,
    Y, Z, Num0, Num1, Num2, Num3, Num4, Num5,
    Num6, Num7, Num8, Num9, F1, F2, F3, F4,
    F5, F6, F7, F8, F9, F10, F11, F12,
    Space, Escape, Enter, Tab, Backspace, LeftShift, RightShift, LeftCtrl,
    RightCtrl, LeftAlt, RightAlt, LeftGui, RightGui, Up, Down, Left,
    Right, Minus, Equals, Comma, Period, Slash, Backslash, Semicolon,
    Apostrophe, LeftBracket, RightBracket, Grave, Delete, Insert, Home, End,
    PageUp, PageDown, KeypadEnter, Keypad0, Keypad1, Keypad2, Keypad3, Keypad4,
    Keypad5, Keypad6, Keypad7, Keypad8, Keypad9,
    Count
};

enum class PadButton : uint8_t
{
    South, East, West, North, Back,
    Guide, Start, LeftStick, RightStick, LeftShoulder,
    RightShoulder, DPadUp, DPadDown, DPadLeft, DPadRight,
    Misc1, RightPaddle1, LeftPaddle1, RightPaddle2, LeftPaddle2,
    Touchpad,
    Count
};

enum class MouseButton : uint8_t { Left, Middle, Right, X1, X2, Count };

const char* InputName(Key key);
const char* InputName(MouseButton button);
const char* InputName(Button button);
const char* InputName(PadButton button);

// 同じ判定規則を物理ボタンと論理ボタンに使う。フレーム外の参照を持たない。
template<class Code>
class ButtonStates
{
public:
    ButtonState State(Code code) const { return mValues.at(static_cast<size_t>(code)); }
    bool Down(Code code) const
    {
        const auto value = State(code);
        return value == ButtonState::Pressed || value == ButtonState::Held;
    }
    bool Pressed(Code code) const { return State(code) == ButtonState::Pressed; }
    bool Released(Code code) const { return State(code) == ButtonState::Released; }

private:
    friend struct InputState;
    friend class detail::InputDevices;
    friend class detail::InputRouter;
    void Advance(Code code, bool down)
    {
        const bool previous = Down(code);
        mValues[static_cast<size_t>(code)] = down
            ? (previous ? ButtonState::Held : ButtonState::Pressed)
            : (previous ? ButtonState::Released : ButtonState::Idle);
    }
    std::array<ButtonState, static_cast<size_t>(Code::Count)> mValues{};
};

// フレーム間のボタン状態とカーソル位置をまとめ、押下や解放を判定する。
class MouseState : public ButtonStates<MouseButton>
{
public:
    // メインウィンドウの論理座標。移動とホイールはフレーム内の累積値。
    const Vector2& Position() const { return mPosition; }
    const Vector2& Delta() const { return mDelta; }
    const Vector2& Wheel() const { return mWheelDelta; }

private:
    friend struct InputState;
    friend class detail::InputDevices;
    friend class detail::InputRouter;
    Vector2 mPosition{}, mDelta{}, mWheelDelta{};
};

// ゲームパッドのボタンの変化とアナログ入力値を保持する。
class GamepadState : public ButtonStates<PadButton>
{
public:
    bool IsConnected() const { return mConnected; }
    std::string Label(PadButton button) const;
    const std::string& Name() const { return mName; }
    const Vector2& LeftStick() const { return mLeft; }
    const Vector2& RightStick() const { return mRight; }
    float LeftTrigger() const { return mLT; }
    float RightTrigger() const { return mRT; }

private:
    friend class detail::InputDevices;
    bool mConnected{};
    std::array<const char*, 4> mFaceLabels{};
    std::string mName;
    Vector2 mLeft{}, mRight{};
    float mLT{}, mRT{};
};

// 論理ボタンと各入力機器の状態を同じフレームで参照するための入力データ。
struct InputState : ButtonStates<Button>
{
    using ButtonStates<Button>::Down;
    using ButtonStates<Button>::Pressed;
    using ButtonStates<Button>::Released;
    using ButtonStates<Button>::State;
    bool Down(InputAction action) const { return Down(ActionButton(action)); }
    bool Pressed(InputAction action) const { return Pressed(ActionButton(action)); }
    bool Released(InputAction action) const { return Released(ActionButton(action)); }
    ButtonState State(InputAction action) const { return State(ActionButton(action)); }
    bool UsingGamepad() const { return mUsingGamepad; }

    static InputState FromPressed(std::initializer_list<Button> buttons)
    {
        InputState input;
        ButtonValues values{};
        for (auto button : buttons)
        {
            values.at(static_cast<size_t>(button)) = true;
        }
        input.UpdateButtons(values);
        return input;
    }

    InputState WithKeyPressed(Key key) const
    {
        InputState input = *this;
        input.Keyboard.Advance(key, false);
        input.Keyboard.Advance(key, true);
        return input;
    }

    // 別窓でゲーム操作を抑止している間も、ツール用の修飾キーは判定する。
    bool ShortcutShift() const
    {
        return mShortcutShift || Keyboard.Down(Key::LeftShift) || Keyboard.Down(Key::RightShift);
    }

    ButtonStates<Key> Keyboard;
    MouseState Mouse;
    GamepadState Gamepad;

    // 右が +X、上が +Y。物理スティックが中立のときは設定された方向キーを使う。
    Vector2 LeftStick() const { return mLeftStick; }
    Vector2 RightStick() const { return mRightStick; }

private:
    friend class detail::InputBindings;
    friend class detail::InputDevices;
    friend class detail::InputRouter;
    bool mShortcutShift{};
    bool mUsingGamepad{};
    using ButtonValues = std::array<bool, static_cast<size_t>(Button::Count)>;
    void UpdateButtons(ButtonValues values);
    Vector2 mLeftStick{}, mRightStick{};
};

struct InputCapture
{
    bool auxiliary{}, keyboard{}, mouse{}, text{}, modal{};
};

// デバイスからの入力をフレームごとに収集し、ゲームが参照する入力状態を更新する。
class InputSystem
{
public:
    InputSystem();
    ~InputSystem();
    const InputState& State() const { return mState; }
    const InputCapture& Capture() const { return mCapture; }
    bool LoadButtonConfig(const std::string& defaults, const std::string& overrides);
    // 直近の入力機器に対応した案内。キーボード操作時は割り当てたキー名を返す。
    std::string ButtonLabel(Button button) const;
    std::string ButtonLabel(InputAction action) const { return ButtonLabel(ActionButton(action)); }
    // 操作中の機器にかかわらず、設定した配列でのパッド表記を返す。
    std::string GamepadLabel(Button button) const;
    std::string GamepadLabel(InputAction action) const { return GamepadLabel(ActionButton(action)); }
    void SetTextInputMode(bool enabled);
    bool IsTextInputMode() const { return mTextInputMode; }

private:
    friend class detail::InputRouter;
    std::unique_ptr<detail::InputDevices> mDevices;
    std::unique_ptr<detail::InputBindings> mBindings;
    InputState mState{};
    InputCapture mCapture{};
    bool mTextInputMode{};
};

} // namespace toy
