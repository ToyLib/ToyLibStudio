#pragma once

#include "KitBehavior/CompositeBehavior.h"
#include "KitBehavior/Presets/WanderBehaviorDesc.h"

namespace toy::kit {

enum class WanderState { Idle, Wander };

// 初期位置を中心とする円周上に目的地を選び、待機と歩行を繰り返す。
class WanderBehavior : public CompositeBehavior<WanderState>
{
public:
    using State = WanderState;

    explicit WanderBehavior(const WanderBehaviorDesc& desc = {});
};

} // namespace toy::kit
