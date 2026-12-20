#pragma once

#include <cmath>
#include <cstdlib>

#include "KitBehavior/IAction.h"

namespace toy::kit {

// 行動開始時に左右を決め、相手を中心に円周上を移動する。
class StrafeAction : public IAction
{
public:
    // speed は円周に沿って 1 秒間に進む距離。対象との水平距離が 0.1 未満のときは移動を休む。
    StrafeAction(int clip, float blendSec, float speed)
        : mClip(clip), mBlendSec(blendSec), mSpeed(speed) {}

    void OnResume(const ActionContext& ctx) override
    {
        ctx.body.CrossFadeAnimation(mClip, mBlendSec);
    }

    void OnEnter(const ActionContext& ctx) override
    {
        mSide = std::rand() % 2 == 0 ? -1.0f : 1.0f;
        OnResume(ctx);
    }

    void OnUpdate(const ActionContext& ctx, float dt) override
    {
        if (!ctx.target)
        {
            return;
        }
        const float radius = ctx.TargetDistance();
        if (radius < 0.1f)
        {
            return;
        }

        const Vector3& center = ctx.target->GetPosition();
        const Vector3 offset = ctx.body.GetPosition() - center;
        // 半径によらず移動速度が一定になるよう、弧の長さから回転角を求める。
        const float angle = mSide * mSpeed * dt / radius;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        ctx.body.SetPosition(Vector3(center.x + offset.x * c - offset.z * s,
                                     ctx.body.GetPosition().y,
                                     center.z + offset.x * s + offset.z * c));
        FaceTowardPointXZ(ctx.body, center);
    }

private:
    int mClip;
    float mBlendSec;
    float mSpeed;
    float mSide { 1.0f };
};

} // namespace toy::kit
