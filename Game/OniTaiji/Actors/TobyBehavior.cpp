#include "TobyBehavior.h"

namespace onitaiji {

// Assets/Scripts/Toby_Field.lua
void TobyField::Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input)
{
    // 移動・ジャンプ・対象切替は技と同じフレームでも受け付ける。
    ctx.Request("ToyKit.Move", &input);
    if (input.Pressed(toy::Button::A))
        ctx.Request("ToyKit.Jump");
    if (input.Pressed(toy::Button::L1) || input.Pressed(toy::Button::R1))
        ctx.Request("OniTaiji.Toby.SelectTarget", &input);

    // L2 を押していないときの B はロック解除。
    if (!input.Down(toy::Button::L2))
    {
        if (input.Pressed(toy::Button::B))
            ctx.Request("OniTaiji.Toby.Release");
        return;
    }

    // 同時押しでは回復、剣攻撃、火球の順に一つだけ選ぶ。
    if (input.Pressed(toy::Button::X))
        ctx.Request("OniTaiji.Toby.Heal");
    else if (input.Pressed(toy::Button::B))
        ctx.Request("OniTaiji.Toby.Slash");
    else if (input.Pressed(toy::Button::Y))
        ctx.Request("OniTaiji.Toby.Fire");
}

// Assets/Scripts/Toby_Battle.lua
void TobyBattle::Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input)
{
    // 移動・ジャンプ・対象切替は技と同じフレームでも受け付ける。
    ctx.Request("ToyKit.Move", &input);
    if (input.Pressed(toy::Button::A))
        ctx.Request("ToyKit.Jump");
    if (input.Pressed(toy::Button::L1) || input.Pressed(toy::Button::R1))
        ctx.Request("OniTaiji.Toby.SelectTarget", &input);

    // L2 を押していないときの B はロック解除。
    if (!input.Down(toy::Button::L2))
    {
        if (input.Pressed(toy::Button::B))
            ctx.Request("OniTaiji.Toby.Release");
        return;
    }

    // 同時押しでは回復、剣攻撃、火球の順に一つだけ選ぶ。
    if (input.Pressed(toy::Button::X))
        ctx.Request("OniTaiji.Toby.Heal");
    else if (input.Pressed(toy::Button::B))
        ctx.Request("OniTaiji.Toby.Slash");
    else if (input.Pressed(toy::Button::Y))
        ctx.Request("OniTaiji.Toby.Fire");
}

} // namespace onitaiji
