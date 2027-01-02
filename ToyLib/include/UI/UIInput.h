#pragma once
#include "Input/InputSystem.h"
#include <algorithm>

namespace toy {

// 方向だけをリピートする。フォーカス復帰時に押しっぱなしだった入力は再押下まで待つ。
class UIRepeat
{
public:
    bool Pulse(bool pressed, bool down)
    {
        if (!down)
        {
            mActive = false;
            return false;
        }
        if (pressed)
        {
            mActive = true;
            mRemaining = 0.4f;
            return true;
        }
        if (!mActive || mRemaining > 0)
        {
            return false;
        }
        mRemaining = 0.09f;
        return true;
    }

    void Advance(float seconds)
    {
        if (mActive)
        {
            mRemaining -= std::max(0.f, seconds);
        }
    }

private:
    bool mActive{};
    float mRemaining{};
};

// UIScreen 単位で保持。キーボード・パッドの割り当ては InputSystem に従う。
class UIInput
{
public:
    bool Up() const { return mUp; }
    bool Down() const { return mDown; }
    bool Left() const { return mLeft; }
    bool Right() const { return mRight; }
    bool Confirm() const { return mConfirm; }
    bool Cancel() const { return mCancel; }
    int Vertical() const { return int(mDown) - int(mUp); }
    int Horizontal() const { return int(mRight) - int(mLeft); }

    static int MoveSelection(int current, int delta, int count, bool wrap)
    {
        if (count <= 0)
        {
            return 0;
        }
        const int next = current + delta;
        return wrap ? (next % count + count) % count : std::clamp(next, 0, count - 1);
    }

    void Advance(float seconds)
    {
        for (auto& repeat : mRepeat)
        {
            repeat.Advance(seconds);
        }
    }

    void Read(const InputState& input)
    {
        const auto direction = [&](int index, Button pad, Button left, Button right)
        {
            return mRepeat[index].Pulse(input.Pressed(pad) || input.Pressed(left) || input.Pressed(right),
                                        input.Down(pad) || input.Down(left) || input.Down(right));
        };
        mUp = direction(0, Button::DPadUp, Button::LeftStickUp, Button::RightStickUp);
        mDown = direction(1, Button::DPadDown, Button::LeftStickDown, Button::RightStickDown);
        mLeft = direction(2, Button::DPadLeft, Button::LeftStickLeft, Button::RightStickLeft);
        mRight = direction(3, Button::DPadRight, Button::LeftStickRight, Button::RightStickRight);
        mConfirm = input.Pressed(Button::A);
        mCancel = input.Pressed(Button::B) || input.Keyboard.Pressed(Key::Escape);
    }

private:
    UIRepeat mRepeat[4];
    bool mUp{}, mDown{}, mLeft{}, mRight{}, mConfirm{}, mCancel{};
};

} // namespace toy
