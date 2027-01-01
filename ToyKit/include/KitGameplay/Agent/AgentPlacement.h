#pragma once

#include "Utils/MathUtil.h"
#include <optional>

namespace toy::kit {

// OnStart で初期位置を参照する行動には、生成時にこの配置を渡す。
struct AgentPlacement
{
    Vector3 position{};
    Quaternion rotation{Quaternion::Identity};
    std::optional<float> scale{};
};

} // namespace toy::kit
