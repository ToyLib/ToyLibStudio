#pragma once

#include "KitCharacter/Control/PlayerControlDesc.h"
#include "Input/InputSystem.h"

namespace toy::kit::character {

// Character と InputState を渡す。独自操作でも対象変更と移動を個別に呼び出せる。
void SelectPlayerTarget(auto& body, const auto& input)
{
    if (input.Pressed(Button::L1))
    {
        body.SelectPrevTarget();
    }
    if (input.Pressed(Button::R1))
    {
        body.SelectNextTarget();
    }
}

// 空中ではジャンプを優先し、地上では独自技が始まった場合に移動で上書きしない。
void PlayPlayerMovement(auto& body, const PlayerMotions& motions, auto&& tryAction)
{
    if (body.GetVerticalVelocity() != 0.f)
    {
        body.PlayAnimation(motions.jump);
    }
    else if (!tryAction())
    {
        const bool moving = body.IsMoving();
        const bool locked = body.IsTargetLocked();
        const int clip = motions.GroundClip(moving, locked);
        if (!moving && motions.idle != motions.battleIdle)
        {
            const auto* player = body.MotionPlayer();
            if (player && player->IsLooping())
            {
                // 同じ待機を毎フレーム Play すると進行中のブレンドが解除される。
                const int current = player->CurrentClip();
                if (current == motions.idle || current == motions.battleIdle)
                {
                    constexpr float kReadySeconds = 0.45f;
                    constexpr float kRelaxSeconds = 0.65f;
                    body.CrossFadeAnimation(clip, locked ? kReadySeconds : kRelaxSeconds);
                    return;
                }
            }
        }
        body.PlayAnimation(clip);
    }
}

void StandardPlayerInput(auto& body, const auto& input, const PlayerMotions& motions, auto&& tryAction)
{
    if (body.IsDefeated())
    {
        return;
    }
    // 移動制限中や単発アニメーションの再生中も解除だけは受け付ける。
    if (input.Pressed(Button::B))
    {
        body.ReleaseTarget();
    }
    if (!body.IsMovable() || body.IsPlayingAnimationOnce())
    {
        return;
    }

    if (input.Pressed(Button::L2))
    {
        body.TryLockOnTarget();
    }
    SelectPlayerTarget(body, input);
    if (input.Pressed(Button::A) && body.GetVerticalVelocity() == 0.f)
    {
        body.Jump();
    }
    PlayPlayerMovement(body, motions, tryAction);
}

} // namespace toy::kit::character
