#include "KitWorld/Effect/EffectActorDesc.h"
#include <cmath>
#include <stdexcept>

namespace toy::kit {
void EffectActorDesc::Validate() const
{
    if (!std::isfinite(scale) || scale <= 0)
    {
        throw std::invalid_argument("Invalid effect scale");
    }
    if (light && !light->IsValid())
    {
        throw std::invalid_argument("Invalid effect light");
    }
    if (particle)
    {
        particle->Validate();
    }
}
}
