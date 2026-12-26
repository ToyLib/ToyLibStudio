#include "../JsonDocument.h"
#include "KitProjectile/ProjectileCreateInfo.h"
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/ProjectileDesc.h"
#include "Utils/JsonHelper.h"
#include "../JsonKeys.h"
#include <algorithm>
#include <fstream>
#include "KitCore/DefinitionPaths.h"
#include <cmath>
#include <limits>

namespace toy::kit {
using Json = nlohmann::json;

namespace fs = std::filesystem;

std::vector<std::string> ListProjectileIds(const DefinitionPaths& paths)
{
    std::vector<std::string> ids;
    if (paths.DataRoot().empty()) return ids;
    std::error_code ec;
    const auto dir = paths.DefinitionDirectory(DefinitionPaths::Projectiles);
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
    {
        const auto& path = it->path();
        if (path.extension() != ".json" || !it->is_regular_file(ec)) continue;
        const auto id = path.stem().string();
        if (DefinitionPaths::ValidId(id)) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

static void CheckScriptName(const std::string& name)
{
    if (!name.ends_with(".lua") || !DefinitionPaths::ValidId(name.substr(0, name.size() - 4)))
        throw std::invalid_argument("Expected a Lua filename such as Orbit.lua");
}

fs::path ProjectileScriptPath(const DefinitionPaths& paths, const std::string& name)
{
    CheckScriptName(name);
    const auto path = paths.ScriptFile(DefinitionPaths::ProjectileScripts, name);
    if (path.empty()) throw std::invalid_argument("Invalid projectile script path");
    return path;
}

std::string ReadProjectileScript(const DefinitionPaths& paths, const std::string& name)
{
    const auto path = ProjectileScriptPath(paths, name);
    std::ifstream input(path, std::ios::binary);
    if (!input || !fs::is_regular_file(path)) throw std::runtime_error("Cannot read " + path.string());
    return {std::istreambuf_iterator<char>(input), {}};
}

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

ProjectileCreateInfo MakeProjectileCreateInfo(Application& app, const ProjectileDesc& desc)
{
    ValidateProjectile(desc);
    ProjectileCreateInfo info;
    info.lifeTime = desc.LifeTime();
    auto particle = LoadParticle(app, desc.particle);
    if (particle.id.empty()) throw std::runtime_error("Missing particle: " + desc.particle);
    info.effect.particle = std::move(particle);
    return info;
}

void ValidateProjectile(const ProjectileDesc& d)
{
    if (!DefinitionPaths::ValidId(d.particle)) throw std::invalid_argument("Select a valid particle ID");
    const auto& m = d.motion;
    if (!std::isfinite(m.speed) || !std::isfinite(m.homingRate) || !std::isfinite(d.LifeTime()) ||
        m.speed < 0 || m.chargeSec < 0 || m.homingRate < 0 || d.flightSec <= 0)
        throw std::invalid_argument("Invalid motion or flight duration");
    if (d.impact)
    {
        const auto& hit = *d.impact;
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
    if (!d.individualScript.empty()) CheckScriptName(d.individualScript);
    if (!d.groupScript.empty())
    {
        if (!d.orbit) throw std::invalid_argument("Group script requires an orbit");
        CheckScriptName(d.groupScript);
    }
    if (d.orbit)
    {
        if (m.chargeSec != 0) throw std::invalid_argument("Orbit requires zero charge");
        GroupBehavior(*d.orbit, m.speed);
    }
}

void ValidateProjectileAsset(const ProjectileAsset& asset)
{
    ValidateProjectile(asset.desc);
    if (asset.desc.individualScript.empty() != asset.individualSource.empty() ||
        asset.desc.groupScript.empty() != asset.groupSource.empty())
        throw std::invalid_argument("Each Lua behavior requires a filename and source");
    MakeProjectileBehavior(asset);
    if (asset.desc.orbit) MakeGroupBehavior(asset);
}

static ProjectileAsset Resolve(const DefinitionPaths& paths, const ProjectileDesc& desc)
{
    ProjectileAsset asset;
    asset.desc = desc;
    if (!desc.individualScript.empty()) asset.individualSource = ReadProjectileScript(paths, desc.individualScript);
    if (!desc.groupScript.empty()) asset.groupSource = ReadProjectileScript(paths, desc.groupScript);
    ValidateProjectileAsset(asset);
    return asset;
}

std::string ProjectileJson(const ProjectileDesc& d)
{
    ValidateProjectile(d);
    Json j{{"format","ToyKit.Projectile.1"}, {"particle",d.particle}, {"flightSec",d.flightSec},
           {"motion", {{"speed",d.motion.speed},{"chargeSec",d.motion.chargeSec},{"homingRate",d.motion.homingRate}}}};
    if (d.impact)
    {
        const auto& h = *d.impact;
        j["impact"] = {{"colliderHalfSize", h.colliderHalfSize}, {"damage", h.damage},
                       {"inheritKnockback", h.inheritKnockback}, {"lingerSec", h.lingerSec},
                       {"particle", h.particle}, {"particleSec", h.particleSec},
                       {"hitSE", h.hitSE}, {"volume", h.volume}};
    }
    if (!d.individualScript.empty()) j["individualScript"] = d.individualScript;
    if (!d.groupScript.empty()) j["groupScript"] = d.groupScript;
    if (d.orbit)
    {
        const auto& o = *d.orbit;
        j["orbit"] = {{"count",o.count},{"radius",o.radius},{"orbitSec",o.orbitSec},{"intervalSec",o.intervalSec},
                      {"startDeg",o.startDeg},{"arcDeg",o.arcDeg},{"radial",o.radial},{"startHeight",o.startHeight}};
    }
    return j.dump(2);
}

static float Number(const Json& object, const char* key)
{
    const auto& value = object.at(key);
    if (!value.is_number()) throw std::invalid_argument(std::string(key) + " must be a number");
    return value.get<float>();
}

ProjectileDesc ReadProjectile(const fs::path& file)
{
    std::ifstream input(file);
    const auto j = Json::parse(input);
    if (j.at("format") != "ToyKit.Projectile.1") throw std::invalid_argument("Unsupported projectile format");
    detail::CheckKeys(j, {"format","particle","motion","flightSec","individualScript","groupScript","orbit","impact"});
    ProjectileDesc d;
    d.particle = j.at("particle").get<std::string>();
    const auto& m = j.at("motion");
    detail::CheckKeys(m, {"speed","chargeSec","homingRate"});
    d.motion = {Number(m,"speed"), Number(m,"chargeSec"), Number(m,"homingRate")};
    d.flightSec = Number(j,"flightSec");
    d.individualScript = j.value("individualScript", "");
    d.groupScript = j.value("groupScript", "");
    if (j.contains("impact"))
    {
        const auto& h = j.at("impact");
        detail::CheckKeys(h, {"colliderHalfSize","damage","inheritKnockback","lingerSec",
                              "particle","particleSec","hitSE","volume"});
        if (!h.at("damage").is_number_integer() || h.at("damage") < 0 ||
            h.at("damage") > std::numeric_limits<int>::max())
            throw std::invalid_argument("Invalid projectile damage");
        d.impact = ProjectileImpactDesc{Number(h, "colliderHalfSize"), h.at("damage").get<int>(),
            h.at("inheritKnockback").get<bool>(), Number(h, "lingerSec"), h.at("particle").get<std::string>(),
            Number(h, "particleSec"), h.at("hitSE").get<std::string>(), Number(h, "volume")};
    }
    if (j.contains("orbit"))
    {
        const auto& o = j.at("orbit");
        detail::CheckKeys(o, {"count","radius","orbitSec","intervalSec","startDeg","arcDeg","radial","startHeight"});
        if (!o.at("count").is_number_integer() || o.at("count") < 1 || o.at("count") > MaxProjectileCount)
            throw std::invalid_argument("Invalid projectile count");
        d.orbit = OrbitDesc{o.at("count").get<int>(), Number(o,"radius"), Number(o,"orbitSec"),
                            Number(o,"intervalSec"), Number(o,"startDeg"), Number(o,"arcDeg"), o.at("radial").get<bool>(),
                            o.contains("startHeight") ? Number(o,"startHeight") : 0.f};
    }
    ValidateProjectile(d);
    return d;
}

ProjectileAsset LoadProjectile(const DefinitionPaths& paths, const fs::path& file)
{
    return Resolve(paths, ReadProjectile(file));
}

void SaveProjectile(const DefinitionPaths& paths, const fs::path& file, const ProjectileDesc& d, const ProjectileDesc* original)
{
    const auto data = Json::parse(ProjectileJson(d));
    Resolve(paths, d);
    if (!file.parent_path().empty()) fs::create_directories(file.parent_path());
    detail::SaveDefinition(file, data, original, ReadProjectile, [](const auto& value) {
        return Json::parse(ProjectileJson(value));
    });
}
} // namespace toy::kit
