#pragma once

#include <algorithm>

#include "KitBehavior/IAction.h"

namespace toy::kit {

// 出現位置の周囲に目的地を選び、指定された時間をかけて歩く。
class WanderAction : public IAction
{
public:
    // radius は基準位置から目的地までの距離。歩く時間は AddAction の時間範囲で調整する。
    WanderAction(int clip, float blendSec, float radius)
        : mClip(clip), mBlendSec(blendSec), mRadius(radius) {}

    void OnResume(const ActionContext& ctx) override
    {
        ctx.body.CrossFadeAnimation(mClip, mBlendSec);
    }

    void OnEnter(const ActionContext& ctx) override
    {
        mDestination = ctx.homePosition + PickRandomDirectionXZ() * mRadius;
        OnResume(ctx);
    }

    void OnUpdate(const ActionContext& ctx, float dt) override
    {
        if (dt <= 0.0f)
        {
            return;
        }
        // 経過時間には今回の dt が含まれるため、移動前の残り時間に戻して速度を求める。
        const float remaining = std::max(dt, ctx.duration - ctx.elapsedTime + dt);
        FaceTowardPointXZ(ctx.body, mDestination);
        MoveTowardPointXZ(ctx.body, mDestination, GetDistanceXZ(ctx.body, mDestination) / remaining, dt, 0.0f);
    }

private:
    int mClip;
    float mBlendSec;
    float mRadius;
    Vector3 mDestination { Vector3::Zero };
};

} // namespace toy::kit
