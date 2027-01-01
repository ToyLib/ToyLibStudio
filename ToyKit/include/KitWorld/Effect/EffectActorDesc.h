#pragma once
#include "KitWorld/Particle/ParticleEffectDesc.h"
#include <optional>

namespace toy::kit {

struct EffectActorDesc
{
    std::optional<ParticleEffectDesc> particle;
    // 指定時は粒子の付属光を置き換える。enabled=false で明示的に消灯。
    std::optional<LocalLightDesc> light;
    float scale{1.f};

    void Validate() const;
};

} // namespace toy::kit
