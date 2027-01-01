#include "KitScene/Environment/EnvironmentAsset.h"
#include "Utils/Log.h"

namespace toy::kit {

ParticleCatalog ResolveEnvironmentParticles(const ParticleCatalog& catalog, const EnvironmentDesc& desc)
{
    ParticleCatalog result;
    for (const auto& ref : desc.particles)
    {
        if (result.contains(ref.type))
        {
            continue;
        }
        if (auto it = catalog.find(ref.type); it != catalog.end())
        {
            result.emplace(*it);
        }
        else
        {
            LogError("Environment: missing particle %s", ref.type.c_str());
        }
    }
    return result;
}

EnvironmentAsset ResolveEnvironment(const ParticleCatalog& catalog, const EnvironmentDesc& desc)
{
    desc.Validate();
    return {desc, ResolveEnvironmentParticles(catalog, desc)};
}

} // namespace toy::kit
