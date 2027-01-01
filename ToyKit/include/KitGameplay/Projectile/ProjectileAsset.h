#pragma once
#include "KitGameplay/Projectile/ProjectileDesc.h"
#include "KitWorld/Particle/ParticleCatalog.h"

namespace toy::kit {
// 実行用に読み込んだソースと Designer の編集中のソース。JSON にはファイル名だけを記録する。
struct ProjectileAsset
{
    bool operator==(const ProjectileAsset&) const = default;
    void Validate() const;
    ProjectileDesc desc;
    std::string individualSource;
    std::string groupSource;
};

struct ProjectileParticles
{
    ParticleEffectDesc flight;
    std::optional<ParticleEffectDesc> impact;
};

ProjectileParticles ResolveProjectileParticles(const ParticleCatalog& catalog, const ProjectileDesc& desc);
}
