#pragma once

#include "KitEvent/Events.h"
#include <cstdint>
#include <optional>

namespace toy::kit::runtime {

struct GuardProgress
{
    Vector3 forward{};
    float angleDeg{}, reduction{};
    bool ready{};
    std::uint64_t targetId{};
    bool blockedTarget{};
    std::optional<GuardedEvent> lastGuarded{};
};

} // namespace toy::kit::runtime
