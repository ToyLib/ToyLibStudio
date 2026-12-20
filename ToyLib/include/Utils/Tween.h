#pragma once

#include "Utils/Easing.h"
#include <algorithm>

namespace toy {

// 呼び出し側の時計で進む補間。既定は 0 → 1。位置や回転には GetValue() を補間係数として渡す。
class Tween
{
public:
    explicit Tween(float seconds, Ease ease = Ease::Linear)
        : mDuration(std::max(0.f, seconds)), mEase(ease) {}

    void Update(float dt)
    {
        if (dt > 0.f)
        {
            mElapsed = std::min(mDuration, mElapsed + dt);
        }
    }

    bool IsFinished() const { return mElapsed >= mDuration; }
    // GetProgress は経過時間の割合、GetValue はイージングを適用した値。
    // 所要時間が 0 以下なら生成直後から完了し、目標値を返す。
    float GetProgress() const { return IsFinished() ? 1.f : mElapsed / mDuration; }

    float GetValue() const
    {
        if (IsFinished())
        {
            return mTo;
        }
        if (mElapsed == 0.f)
        {
            return mFrom;
        }
        return Math::Lerp(mFrom, mTo, ApplyEase(mEase, GetProgress()));
    }

    // 途中で目標を変更するときも、その瞬間の値から同じ曲線で開始する。
    void Retarget(float target, float seconds)
    {
        mFrom = GetValue();
        mTo = target;
        mDuration = std::max(0.f, seconds);
        mElapsed = 0.f;
    }

private:
    float mDuration;
    Ease mEase;
    float mElapsed = 0.f;
    float mFrom = 0.f;
    float mTo = 1.f;
};

} // namespace toy
