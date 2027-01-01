#pragma once
#include "KitGameplay/Projectile/ProjectileAsset.h"
#include <map>

namespace toy::kit {
struct SkillProjectile
{
    ProjectileAsset asset;
    ProjectileParticles particles;
};
using SkillProjectiles = std::map<std::string, SkillProjectile>;
}
