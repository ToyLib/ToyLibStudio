#pragma once

#include "KitBehavior/IAction.h"

namespace toy::kit {

// 観察中は水平距離が mRange 以内の対象に向き続ける。範囲外では直前の向きを保つ。
class ObserveAction : public IAction
{
public:
    // range は旋回する範囲で、観察を終える距離は遷移条件で別に指定する。
    ObserveAction(int clip, float blendSec, float range)
        : mClip(clip), mBlendSec(blendSec), mRange(range) {}

    void OnResume(const ActionContext& ctx) override
    {
        ctx.body.CrossFadeAnimation(mClip, mBlendSec);
    }

    void OnEnter(const ActionContext& ctx) override
    {
        OnResume(ctx);
    }

    void OnUpdate(const ActionContext& ctx, float) override
    {
        if (ctx.target && ctx.TargetDistance() <= mRange)
        {
            FaceTowardPointXZ(ctx.body, ctx.target->GetPosition());
        }
    }

private:
    int mClip;
    float mBlendSec;
    float mRange;
};

} // namespace toy::kit
