#pragma once

#include <algorithm>
#include <cmath>

namespace toy::kit {

// 秒単位。未使用時と待ち時間ゼロでは即座に使用可能。
class Cooldown
{
public:
    void Start(float seconds)
    {
        mDuration = std::isfinite(seconds) && seconds > 0.f ? seconds : 0.f;
        mRemaining = mDuration;
    }
    void Update(float dt)
    {
        if (dt > 0.f && std::isfinite(dt))
        {
            mRemaining = std::max(0.0, mRemaining - dt);
        }
    }
    bool IsReady() const { return mRemaining == 0.f; }
    bool IsActive() const { return !IsReady(); }
    float Progress() const
    {
        if (IsReady())
        {
            return 1.f;
        }
        // 丸めで再使用可能になる前に 100% と表示されるのを防ぐ。
        return std::min(static_cast<float>(1.0 - mRemaining / mDuration), std::nextafter(1.f, 0.f));
    }

private:
    float mDuration = 0.f;
    double mRemaining = 0.0; // 毎フレームの減算による誤差を抑える
};

} // namespace toy::kit
