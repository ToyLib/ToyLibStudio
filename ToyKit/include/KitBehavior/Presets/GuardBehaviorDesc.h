#pragma once

namespace toy::kit {

// guardRadius は持ち場からの半径、loseDistance は本体と対象の距離。警戒時間は秒単位。
struct GuardBehaviorDesc
{
    float guardRadius      { 15.0f };
    float loseDistance     { 20.0f };
    float alertDuration    { 1.0f };
    float stopRange        { 2.0f };
    float chaseSpeed       { 6.0f };
    float returnSpeed      { 3.0f };
    int idleAnim           { 0 };
    int alertAnim          { 1 };
    int chaseAnim          { 2 };
    int returnAnim         { 3 };
    float animBlendSec     { 0.3f };
};

} // namespace toy::kit
