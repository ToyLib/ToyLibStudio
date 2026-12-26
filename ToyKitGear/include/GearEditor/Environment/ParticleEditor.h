#pragma once

#include "KitParticle/ParticleEffectDesc.h"
#include <vector>

namespace toy {
class Application;
}

namespace toy::kit::gear {

bool EditParticles(Application& app, std::vector<ParticleRef>& refs, bool environment);

} // namespace toy::kit::gear
