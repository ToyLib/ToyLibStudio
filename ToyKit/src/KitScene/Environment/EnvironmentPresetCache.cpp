#include "KitScene/Environment/EnvironmentPresetCache.h"
#include <stdexcept>

namespace toy::kit {

EnvironmentPresetCache::EnvironmentPresetCache(const EnvironmentDesc& initial,
                                               std::shared_ptr<const ParticleCatalog> catalog)
    : mCatalog(std::move(catalog))
{
    if (!mCatalog)
    {
        throw std::invalid_argument("Missing particle catalog");
    }
    Store(mCurrent, initial);
}

void EnvironmentPresetCache::Store(const std::string& id, const EnvironmentDesc& settings)
{
    mPresets.insert_or_assign(id, ResolveEnvironment(*mCatalog, settings));
}

bool EnvironmentPresetCache::Select(const std::string& id)
{
    if (!mPresets.contains(id))
    {
        return false;
    }
    mCurrent = id;
    return true;
}

void EnvironmentPresetCache::ReplaceParticleCatalog(std::shared_ptr<const ParticleCatalog> catalog)
{
    if (!catalog)
    {
        throw std::invalid_argument("Missing particle catalog");
    }
    mCatalog = std::move(catalog);
    for (auto& [id, preset] : mPresets)
    {
        preset.particles = ResolveEnvironmentParticles(*mCatalog, preset.desc);
    }
}

ParticleCatalog EnvironmentPresetCache::ParticlesFor(const EnvironmentDesc& settings) const
{
    return ResolveEnvironmentParticles(*mCatalog, settings);
}

} // namespace toy::kit
