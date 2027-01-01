#pragma once

#include "KitScene/Environment/EnvironmentDesc.h"
#include "KitWorld/Particle/ParticleCatalog.h"

namespace toy::kit {

struct EnvironmentAsset
{
    EnvironmentDesc desc;
    ParticleCatalog particles;
};

ParticleCatalog ResolveEnvironmentParticles(const ParticleCatalog& catalog, const EnvironmentDesc& desc);
EnvironmentAsset ResolveEnvironment(const ParticleCatalog& catalog, const EnvironmentDesc& desc);

} // namespace toy::kit
