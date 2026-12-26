#pragma once

#include "KitScene/EnvironmentDesc.h"
#include "KitParticle/ParticleCatalog.h"

namespace toy::kit {

struct EnvironmentAsset
{
    EnvironmentDesc desc;
    ParticleCatalog particles;
};

ParticleCatalog ResolveEnvironmentParticles(const ParticleCatalog& catalog, const EnvironmentDesc& desc);
EnvironmentAsset ResolveEnvironment(const ParticleCatalog& catalog, const EnvironmentDesc& desc);

} // namespace toy::kit
