#pragma once

#include "KitWorld/Particle/ParticleEffectDesc.h"
#include <vector>

namespace toy::kit {
class DefinitionPaths;
}

namespace toy::kit::gear {

bool EditParticles(const DefinitionPaths& paths, std::vector<ParticleRef>& refs, bool environment);

} // namespace toy::kit::gear
