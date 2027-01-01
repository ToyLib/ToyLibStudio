#include "KitWorld/Light/LocalLightDesc.h"
#include <cmath>

namespace toy::kit {

bool LocalLightDesc::IsValid() const
{
    auto finite = [](Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
    auto nonnegative = [](float f) { return std::isfinite(f) && f >= 0; };
    return finite(position) && finite(target) && finite(color) && color.x >= 0 && color.y >= 0 && color.z >= 0 &&
           nonnegative(intensity) && nonnegative(radius) && nonnegative(constant) && constant >= .001f &&
           nonnegative(linear) && nonnegative(quadratic) && innerAngle >= 0 && innerAngle <= outerAngle &&
           outerAngle <= 90 && (type == LocalLightType::Point ||
           (type == LocalLightType::Spot && (target - position).LengthSq() > 1.e-8f));
}

}
