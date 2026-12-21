#pragma once

#include "KitBehavior/CompositeBehavior.h"
#include "KitBehavior/Presets/GuardBehaviorDesc.h"

namespace toy::kit {

enum class GuardState { Idle, Alert, Chase, Return };

// 持ち場の周囲で SetTarget の相手を視認すると警戒し、追跡終了後は持ち場に戻る。
class GuardBehavior : public CompositeBehavior<GuardState>
{
public:
    using State = GuardState;

    explicit GuardBehavior(const GuardBehaviorDesc& desc = {});
};

} // namespace toy::kit
