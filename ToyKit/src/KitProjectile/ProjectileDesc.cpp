#include "KitProjectile/ProjectileDesc.h"
#include "KitCore/DefinitionPaths.h"
#include <cmath>
#include <stdexcept>

namespace toy::kit {
void ProjectileDesc::ValidateScriptName(const std::string& name)
{
    if (!name.ends_with(".lua") || !DefinitionPaths::ValidId(name.substr(0, name.size() - 4)))
        throw std::invalid_argument("Expected a Lua filename such as Orbit.lua");
}

void OrbitDesc::Validate(float speed) const
{
    if (!std::isfinite(startHeight) || !std::isfinite(startDeg) || !(arcDeg > 0 && arcDeg <= 360) ||
        count < 1 || count > MaxProjectileCount || !std::isfinite(radius) || radius <= 0 ||
        !std::isfinite(orbitSec) || orbitSec < 0 || !std::isfinite(intervalSec) ||
        intervalSec < 0 || !std::isfinite(speed) || speed < 0 || !std::isfinite(speed / radius))
        throw std::invalid_argument("Invalid orbit");
}

void ProjectileDesc::Validate() const
{
    if (!DefinitionPaths::ValidId(particle)) throw std::invalid_argument("Select a valid particle ID");
    const auto& m = motion;
    if (!std::isfinite(m.speed) || !std::isfinite(m.homingRate) || !std::isfinite(LifeTime()) ||
        m.speed < 0 || m.chargeSec < 0 || m.homingRate < 0 || flightSec <= 0)
        throw std::invalid_argument("Invalid motion or flight duration");
    if (impact)
    {
        const auto& hit = *impact;
        if (!std::isfinite(hit.colliderHalfSize) || hit.colliderHalfSize <= 0 || hit.damage < 0 ||
            !std::isfinite(hit.lingerSec) || hit.lingerSec < 0 ||
            !std::isfinite(hit.particleSec) || hit.particleSec <= 0 ||
            !std::isfinite(hit.volume) || hit.volume < 0 || hit.volume > 1 ||
            (!hit.particle.empty() && !DefinitionPaths::ValidId(hit.particle)))
            throw std::invalid_argument("Invalid projectile impact");
        const auto& path = hit.hitSE;
        if (!path.empty() && ((!path.starts_with(DefinitionPaths::Prefix(DefinitionPaths::SE)) && !path.starts_with("ToyKit/SE/") &&
             !path.starts_with("Assets/SE/")) || path.find("..") != std::string::npos ||
             path.find('\\') != std::string::npos || path.find('\0') != std::string::npos || path.ends_with('/')))
            throw std::invalid_argument("Invalid impact SE path");
    }
    if (!individualScript.empty()) ValidateScriptName(individualScript);
    if (!groupScript.empty())
    {
        if (!orbit) throw std::invalid_argument("Group script requires an orbit");
        ValidateScriptName(groupScript);
    }
    if (orbit)
    {
        if (m.chargeSec != 0) throw std::invalid_argument("Orbit requires zero charge");
        orbit->Validate(m.speed);
    }
}

}
