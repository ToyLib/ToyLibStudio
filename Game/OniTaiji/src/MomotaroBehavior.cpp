#include "MomotaroBehavior.h"

namespace onitaiji {

// KitGear/Scripts/Behaviors/Momotaro_Field.lua
// 探索中の入力を読み、通常操作を要求してから L2 との組み合わせを判定する。
void MomotaroField::Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input)
{
    // 移動・ジャンプ・対象切替は技と同じフレームでも受け付ける。
    ctx.Request("ToyKit.Move", &input);
    if (input.Pressed(toy::Button::A))
    {
        ctx.Request("ToyKit.Jump");
    }
    if (input.Pressed(toy::Button::L1) || input.Pressed(toy::Button::R1))
    {
        ctx.Request("ToyKit.SelectTarget", &input);
    }

    // L2 を押していないときの B はロック解除。
    if (!input.Down(toy::Button::L2))
    {
        if (input.Pressed(toy::Button::B))
        {
            ctx.Request("ToyKit.ReleaseTarget");
        }
        return;
    }

    // 同時押しでは回復、剣攻撃、火球の順に一つだけ選ぶ。
    if (input.Pressed(toy::Button::X))
    {
        ctx.Request("OniTaiji.Momotaro.Heal");
    }
    else if (input.Pressed(toy::Button::B))
    {
        ctx.Request("ToyKit.Melee");
    }
    else if (input.Pressed(toy::Button::Y))
    {
        ctx.Request("ToyKit.FireProjectile");
    }
}

// KitGear/Scripts/Behaviors/Momotaro_Battle.lua
// 戦闘中も探索と同じ操作順を使い、同時に複数の技が要求されるのを防ぐ。
void MomotaroBattle::Input(toy::kit::runtime::BehaviorContext& ctx, const toy::InputState& input)
{
    // 移動・ジャンプ・対象切替は技と同じフレームでも受け付ける。
    ctx.Request("ToyKit.Move", &input);
    if (input.Pressed(toy::Button::A))
    {
        ctx.Request("ToyKit.Jump");
    }
    if (input.Pressed(toy::Button::L1) || input.Pressed(toy::Button::R1))
    {
        ctx.Request("ToyKit.SelectTarget", &input);
    }

    // L2 を押していないときの B はロック解除。
    if (!input.Down(toy::Button::L2))
    {
        if (input.Pressed(toy::Button::B))
        {
            ctx.Request("ToyKit.ReleaseTarget");
        }
        return;
    }

    // 同時押しでは回復、剣攻撃、火球の順に一つだけ選ぶ。
    if (input.Pressed(toy::Button::X))
    {
        ctx.Request("OniTaiji.Momotaro.Heal");
    }
    else if (input.Pressed(toy::Button::B))
    {
        ctx.Request("ToyKit.Melee");
    }
    else if (input.Pressed(toy::Button::Y))
    {
        ctx.Request("ToyKit.FireProjectile");
    }
}

} // namespace onitaiji
