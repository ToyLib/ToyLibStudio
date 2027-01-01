#pragma once
#include "KitWorld/Particle/ParticleEffectDesc.h"

namespace toy {
class Actor;
class ParticleComponent;
}

namespace toy::kit {
ParticleComponent* AttachParticle(Actor& actor, const ParticleEffectDesc& definition,
                                  const ParticleRef& ref = {}, ParticleComponent* reuse = nullptr, bool play = true);
}
