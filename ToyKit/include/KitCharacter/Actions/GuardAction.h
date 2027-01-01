#pragma once

#include "KitEvent/Events.h"
#include <optional>

namespace toy::kit::runtime {

struct GuardProgress
{
    Vector3 forward{};
    float angleDeg{}, reduction{};
    bool ready{};
    std::optional<GuardedEvent> lastGuarded{};
};

} // namespace toy::kit::runtime
