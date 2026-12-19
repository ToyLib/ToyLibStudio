#pragma once
#include "KitCharacter/CharacterRuntime.h"

namespace onitaiji {

// Field と Battle で共通のボタン割り当て。技は同時押しでも一つだけ選ぶ。
inline void RequestPlayerActions(auto& ctx, const toy::InputState& input)
{
    using toy::Button;
    ctx.Request("ToyKit.Move", &input);
    if (input.Pressed(Button::A)) ctx.Request("ToyKit.Jump");
    if (input.Pressed(Button::L1) || input.Pressed(Button::R1)) ctx.Request("OniTaiji.SelectTarget", &input);
    if (!input.Down(Button::L2))
    {
        if (input.Pressed(Button::B)) ctx.Request("OniTaiji.Release");
        return;
    }
    if (input.Pressed(Button::X)) ctx.Request("OniTaiji.Heal");
    else if (input.Pressed(Button::B)) ctx.Request("OniTaiji.Slash");
    else if (input.Pressed(Button::Y)) ctx.Request("OniTaiji.Fire");
}

class PlayerBehavior final : public toy::kit::runtime::Behavior
{
    void Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input) override
    {
        RequestPlayerActions(ctx, input);
    }
};

} // namespace onitaiji
