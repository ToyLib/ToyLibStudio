#pragma once

#include "KitBehavior/Presets/FleeBehaviorDesc.h"
#include "KitBehavior/CompositeBehavior.h"

namespace toy::kit {

enum class FleeState { Idle, Flee, Observe };

//=============================================================================
// FleeBehavior
//  対象を視認すると逃走する。fleeDurationMax が正なら、途中で振り返って様子を見る。
//  観察時間が過ぎても、対象が再逃走の範囲に入るまでは観察を続ける。
//=============================================================================
class FleeBehavior : public CompositeBehavior<FleeState>
{
public:
    using State = FleeState;

    // SetTarget で逃走のきっかけになる相手を指定する。対象を失うと観察中でも Idle に戻る。
    explicit FleeBehavior(const FleeBehaviorDesc& desc);
};

} // namespace toy::kit
