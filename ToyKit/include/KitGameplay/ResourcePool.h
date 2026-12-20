#pragma once

#include <algorithm>
#include <cmath>

namespace toy::kit {

// MP やスタミナ。初期値は満タン。回復する条件や速度はゲーム側が指定する。
class ResourcePool
{
public:
    // 最大値が有限の正数でない場合は、最大値と初期値をともに 0 にする。
    explicit ResourcePool(float maximum)
        : mMax(std::isfinite(maximum) && maximum > 0.f ? maximum : 0.f), mValue(mMax) {}

    float Value() const { return mValue; }
    float Max() const { return mMax; }
    // 残量不足、負数、NaN の場合は残量を変えずに false を返す。0 の消費は成功する。
    bool TryConsume(float amount)
    {
        if (!(amount >= 0.f && amount <= mValue))
        {
            return false;
        }
        mValue -= amount;
        return true;
    }
    void Restore(float amount)
    {
        if (amount > 0.f)
        {
            mValue = std::min(mMax, mValue + amount);
        }
    }

private:
    float mMax;
    float mValue;
};

} // namespace toy::kit
