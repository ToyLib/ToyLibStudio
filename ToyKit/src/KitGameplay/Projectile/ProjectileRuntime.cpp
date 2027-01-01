#include "KitGameplay/Projectile/ProjectileAsset.h"
#include "KitGameplay/Projectile/ProjectileCreateInfo.h"
#include "KitGameplay/Projectile/ProjectileGroup.h"

namespace toy::kit {

ProjectileParticles ResolveProjectileParticles(const ParticleCatalog& catalog, const ProjectileDesc& desc)
{
    desc.Validate();
    auto require = [&](const std::string& id) {
        auto particle = catalog.find(id);
        if (particle == catalog.end())
        {
            throw std::runtime_error("Missing particle: " + id);
        }
        return particle->second;
    };
    ProjectileParticles result;
    result.flight = require(desc.particle);
    if (desc.impact && !desc.impact->particle.empty())
    {
        result.impact = require(desc.impact->particle);
    }
    return result;
}

ProjectileBehavior MakeProjectileBehavior(const ProjectileAsset& asset)
{
    return asset.desc.individualScript.empty() ? ProjectileBehavior{} : LuaProjectileBehavior(asset.individualSource);
}

GroupBehavior MakeGroupBehavior(const ProjectileAsset& asset)
{
    const auto& d = asset.desc;
    if (!d.orbit)
    {
        throw std::invalid_argument("Group behavior requires an orbit");
    }
    return GroupBehavior(*d.orbit, d.motion.speed,
                         d.groupScript.empty() ? ProjectileBehavior{} : LuaProjectileBehavior(asset.groupSource));
}

ProjectileCreateInfo MakeProjectileCreateInfo(const ProjectileDesc& desc, const ParticleEffectDesc& particle)
{
    desc.Validate();
    particle.Validate();
    if (particle.id != desc.particle)
    {
        throw std::invalid_argument("Flight particle ID mismatch");
    }
    ProjectileCreateInfo info;
    info.lifeTime = desc.LifeTime();
    info.effect.particle = particle;
    return info;
}

void ProjectileAsset::Validate() const
{
    desc.Validate();
    if (desc.individualScript.empty() != individualSource.empty() ||
        desc.groupScript.empty() != groupSource.empty())
    {
        throw std::invalid_argument("Each Lua behavior requires a filename and source");
    }
    MakeProjectileBehavior(*this);
    if (desc.orbit)
    {
        MakeGroupBehavior(*this);
    }
}

}
