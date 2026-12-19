#pragma once

#include "KitBehavior/IAction.h"

namespace toy::kit {

// 待機に入るときだけ向きを決める。待機中も対象を追って旋回する場合は ObserveAction を使う。
class IdleAction : public IAction
{
public:
    // Keep は現在の向きを保つ。TowardTarget は対象とほぼ重なるときだけ旋回を省く。
    // TowardTargetEvenIfClose はその場合も方向計算の既定値（+Z）を使う。
    enum class Facing { Keep, TowardTarget, TowardTargetEvenIfClose };

    IdleAction(int clip, float blendSec, Facing facing = Facing::TowardTarget)
        : mClip(clip), mBlendSec(blendSec), mFacing(facing) {}

    void OnResume(const ActionContext& ctx) override
    {
        ctx.body.CrossFadeAnimation(mClip, mBlendSec);
    }

    void OnEnter(const ActionContext& ctx) override
    {
        OnResume(ctx);
        if (!ctx.target || mFacing == Facing::Keep)
        {
            return;
        }
        const auto& position = ctx.target->GetPosition();
        if (mFacing == Facing::TowardTargetEvenIfClose)
        {
            FaceDirectionXZ(ctx.body, DirectionTowardPointXZ(ctx.body, position));
        }
        else
        {
            FaceTowardPointXZ(ctx.body, position);
        }
    }

private:
    int mClip;
    float mBlendSec;
    Facing mFacing;
};

} // namespace toy::kit
