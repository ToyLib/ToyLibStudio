#pragma once

#include "KitBehavior/IAction.h"

namespace toy::kit {

// 対象に背を向けて移動する。stopRange が正なら、その距離以内では向きも位置も変えない。
class FleeAction : public IAction
{
public:
    // stopRange は逃走を止める内側の距離。近距離でも逃がす場合は 0 を指定する。
    FleeAction(int clip, float blendSec, float speed, float stopRange)
        : mClip(clip), mBlendSec(blendSec), mSpeed(speed), mStopRange(stopRange) {}

    void OnResume(const ActionContext& ctx) override
    {
        ctx.body.CrossFadeAnimation(mClip, mBlendSec);
    }

    void OnEnter(const ActionContext& ctx) override
    {
        OnResume(ctx);
    }

    void OnUpdate(const ActionContext& ctx, float dt) override
    {
        if (!ctx.target || (mStopRange > 0.0f && ctx.TargetDistance() <= mStopRange))
        {
            return;
        }

        const Vector3 dir = DirectionAwayFromPointXZ(ctx.body, ctx.target->GetPosition());
        FaceDirectionXZ(ctx.body, dir);
        MoveInDirectionXZ(ctx.body, dir, mSpeed, dt);
    }

private:
    int mClip;
    float mBlendSec;
    float mSpeed;
    float mStopRange;
};

} // namespace toy::kit
