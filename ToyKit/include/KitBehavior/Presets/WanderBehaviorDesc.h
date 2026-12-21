#pragma once

namespace toy::kit {

// 待機・歩行時間は各状態に入るたびに秒単位で抽選する。歩行速度は残り時間から計算する。
struct WanderBehaviorDesc
{
    float radius           { 5.0f };
    float idleDurationMin  { 1.0f };
    float idleDurationMax  { 3.0f };
    float walkDurationMin  { 2.0f };
    float walkDurationMax  { 4.0f };
    int idleAnim           { 0 };
    int walkAnim           { 1 };
    float animBlendSec     { 0.3f };
};

} // namespace toy::kit
