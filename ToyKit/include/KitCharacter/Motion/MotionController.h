#pragma once
#include "Animation/AnimationPlayer.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"

namespace toy::kit {
// 毎回現在のプレイヤーを参照し、モデル差し替え前の再生状態を保持しない。
class MotionController
{
public:
    explicit MotionController(SkeletalMeshComponent* skin)
        : mPlayer(skin ? skin->Animation() : nullptr) {}

    void Loop(int clip, float fade, AnimFlags flags) const
    {
        if (!mPlayer)
        {
            return;
        }
        if (fade > 0.f)
        {
            mPlayer->CrossFade(clip, fade, flags);
        }
        else
        {
            mPlayer->Play(clip, flags);
        }
    }

    // 戻り先の省略時は割り込み前のループに戻す。明示的な -1 は終端保持。
    void Once(int clip, OnceOptions options, AnimFlags flags) const
    {
        if (mPlayer)
        {
            mPlayer->PlayOnce(clip, options, flags);
        }
    }

    void TickDialogueIdle(int idle, float dt) const
    {
        if (!mPlayer || idle < 0 || mPlayer->IsPaused() || !mPlayer->IsLooping())
        {
            return;
        }
        if (mPlayer->LoopClip() != idle)
        {
            Loop(idle, .15f, AnimFlags::None);
        }
        if (mPlayer->LoopClip() == idle)
        {
            mPlayer->Update(dt);
        }
    }

private:
    AnimationPlayer* mPlayer;
};
} // namespace toy::kit
