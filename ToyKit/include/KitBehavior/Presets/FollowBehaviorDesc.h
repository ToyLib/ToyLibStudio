#pragma once

namespace toy::kit {

// 停止・歩行開始と減速・走行開始に別の水平距離を指定し、境界での切り替えを抑える。
struct FollowBehaviorDesc
{
    float startDistance    { 4.0f };
    float stopDistance     { 2.0f };
    float catchUpDistance  { 10.0f };
    float resumeDistance   { 6.0f };
    float walkSpeed        { 3.0f };
    float runSpeed         { 8.0f };
    int idleAnim           { 0 };
    int walkAnim           { 1 };
    int runAnim            { 2 };
    float animBlendSec     { 0.3f };
};

} // namespace toy::kit
