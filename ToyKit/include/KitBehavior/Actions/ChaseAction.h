#pragma once

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

#include "KitBehavior/IAction.h"

namespace toy::kit {

// 間合いに入ったら相手を向いたまま待機する。
class ChaseAction : public IAction
{
public:
    // idleClip を省略すると停止中も走行クリップを維持する。
    // dynamicRange を渡すと、対象がいる更新ごとに停止距離を計算し直す。
    ChaseAction(int runClip, std::optional<int> idleClip, float blendSec, float speed, float stopRange,
                std::function<float(const ActionContext&)> dynamicRange = {})
        : mRunClip(runClip), mIdleClip(idleClip), mBlendSec(blendSec),
          mSpeed(speed), mStopRange(stopRange), mDynamicRange(std::move(dynamicRange)) {}

    // 大きな dt でも停止距離を通り越さない。既存の追跡は従来の歩幅を維持する。
    void ClampToStopRange() { mClampToStopRange = true; }

    void OnEnter(const ActionContext& ctx) override
    {
        mCurrentClip = -1;
        // 待機を別の状態に任せる場合、追跡中は走行クリップだけを再生する。
        if (!mIdleClip)
        {
            ctx.body.CrossFadeAnimation(mRunClip, mBlendSec);
        }
    }

    void OnResume(const ActionContext& ctx) override
    {
        ctx.body.CrossFadeAnimation(mCurrentClip >= 0 ? mCurrentClip : mRunClip, mBlendSec);
    }

    void OnUpdate(const ActionContext& ctx, float dt) override
    {
        if (!ctx.target)
        {
            return;
        }

        const auto& position = ctx.target->GetPosition();
        // 停止距離を動的に求める場合は、そのフレームの値を移動とクリップ選択に使う。
        const float range = mDynamicRange ? mDynamicRange(ctx) : mStopRange;
        const float distance = ctx.TargetDistance();
        if (distance > range)
        {
            if (mClampToStopRange && mSpeed > 0.0f)
            {
                dt = std::min(dt, (distance - range) / mSpeed);
            }
            MoveTowardPointXZ(ctx.body, position, mSpeed, dt, range);
        }
        FaceTowardPointXZ(ctx.body, position);

        if (!mIdleClip)
        {
            return;
        }
        // 移動したフレームで待機に切り替えられるよう、移動後の距離を取り直す。
        const int clip = ctx.TargetDistance() <= range ? *mIdleClip : mRunClip;
        if (clip != mCurrentClip)
        {
            ctx.body.CrossFadeAnimation(clip, mBlendSec);
            mCurrentClip = clip;
        }
    }

private:
    int mRunClip;
    std::optional<int> mIdleClip;
    float mBlendSec;
    float mSpeed;
    float mStopRange;
    std::function<float(const ActionContext&)> mDynamicRange;
    bool mClampToStopRange { false };
    int mCurrentClip { -1 };
};

} // namespace toy::kit
