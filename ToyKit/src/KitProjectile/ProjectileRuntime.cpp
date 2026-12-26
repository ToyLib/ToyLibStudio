#include "KitProjectile/ProjectileAsset.h"
#include "KitProjectile/ProjectileCreateInfo.h"
#include "KitProjectile/ProjectileGroup.h"

namespace toy::kit {

ProjectileBehavior MakeProjectileBehavior(const ProjectileAsset& asset)
{
    return asset.desc.individualScript.empty() ? ProjectileBehavior{} : LuaProjectileBehavior(asset.individualSource);
}

GroupBehavior MakeGroupBehavior(const ProjectileAsset& asset)
{
    const auto& d = asset.desc;
    if (!d.orbit) throw std::invalid_argument("Group behavior requires an orbit");
    return GroupBehavior(*d.orbit, d.motion.speed,
                         d.groupScript.empty() ? ProjectileBehavior{} : LuaProjectileBehavior(asset.groupSource));
}

ProjectileCreateInfo MakeProjectileCreateInfo(const ProjectileDesc& desc, const ParticleEffectDesc& particle)
{
    desc.Validate();
    particle.Validate();
    if (particle.id != desc.particle) throw std::invalid_argument("Flight particle ID mismatch");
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
        throw std::invalid_argument("Each Lua behavior requires a filename and source");
    MakeProjectileBehavior(*this);
    if (desc.orbit) MakeGroupBehavior(*this);
}

}
