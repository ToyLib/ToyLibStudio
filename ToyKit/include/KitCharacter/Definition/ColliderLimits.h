#pragma once

namespace toy::kit
{

struct ColliderLimits
{
    static constexpr float kMaxOffset{20.f};
    static constexpr float kMaxScale{10.f};

    // ボーン指定時は骨格のローカル単位で半径を指定する。
    static constexpr float MinimumScale(bool boneLocal)
    {
        return boneLocal ? .0001f : .01f;
    }
};

}
