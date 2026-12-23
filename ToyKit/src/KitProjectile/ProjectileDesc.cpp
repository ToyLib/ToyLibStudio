#include "KitProjectile/ProjectileCreateInfo.h"
#include "KitProjectile/ProjectileGroup.h"
#include "KitProjectile/ProjectileDesc.h"
#include "Utils/JsonHelper.h"
#include "../JsonKeys.h"
#include <fstream>
#include "KitStudio/GearPaths.h"
#include <cmath>

namespace toy::kit {
using Json = nlohmann::json;

namespace fs = std::filesystem;

static void CheckScriptName(const std::string& name)
{
    if (!name.ends_with(".lua") || !GearPaths::ValidId(name.substr(0, name.size() - 4)))
        throw std::invalid_argument("Expected a Lua filename such as Orbit.lua");
}

fs::path ProjectileScriptPath(const fs::path& file, const std::string& name)
{
    CheckScriptName(name);
    auto path = file.parent_path().parent_path();
    for (const auto& part : fs::path("Scripts") / "Projectiles" / name)
    {
        path /= part;
        if (fs::is_symlink(fs::symlink_status(path)))
            throw std::invalid_argument("Symlink in projectile script path");
    }
    return path;
}

std::string ReadProjectileScript(const fs::path& file, const std::string& name)
{
    const auto path = ProjectileScriptPath(file, name);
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
    if (!GearPaths::ValidId(d.particle)) throw std::invalid_argument("Select a valid particle ID");
    const auto& m = d.motion;
    if (!std::isfinite(m.speed) || !std::isfinite(m.homingRate) || !std::isfinite(d.LifeTime()) ||
        m.speed < 0 || m.chargeSec < 0 || m.homingRate < 0 || d.flightSec <= 0)
        throw std::invalid_argument("Invalid motion or flight duration");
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

static ProjectileAsset Resolve(const fs::path& file, const ProjectileDesc& desc)
{
    ProjectileAsset asset;
    asset.desc = desc;
    if (!desc.individualScript.empty()) asset.individualSource = ReadProjectileScript(file, desc.individualScript);
    if (!desc.groupScript.empty()) asset.groupSource = ReadProjectileScript(file, desc.groupScript);
    ValidateProjectileAsset(asset);
    return asset;
}

std::string ProjectileJson(const ProjectileDesc& d)
{
    ValidateProjectile(d);
    Json j{{"format","ToyKit.Projectile.1"}, {"particle",d.particle}, {"flightSec",d.flightSec},
           {"motion", {{"speed",d.motion.speed},{"chargeSec",d.motion.chargeSec},{"homingRate",d.motion.homingRate}}}};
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
    detail::CheckKeys(j, {"format","particle","motion","flightSec","individualScript","groupScript","orbit"});
    ProjectileDesc d;
    d.particle = j.at("particle").get<std::string>();
    const auto& m = j.at("motion");
    detail::CheckKeys(m, {"speed","chargeSec","homingRate"});
    d.motion = {Number(m,"speed"), Number(m,"chargeSec"), Number(m,"homingRate")};
    d.flightSec = Number(j,"flightSec");
    d.individualScript = j.value("individualScript", "");
    d.groupScript = j.value("groupScript", "");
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

ProjectileAsset LoadProjectile(const fs::path& file)
{
    return Resolve(file, ReadProjectile(file));
}

void SaveProjectile(const fs::path& file, const ProjectileDesc& d, const std::string& original)
{
    const auto data = Json::parse(ProjectileJson(d));
    Resolve(file, d);
    if (!file.parent_path().empty()) fs::create_directories(file.parent_path());
    if (original.empty() ? !JsonHelper::CreateNewFile(file, data)
                         : original != ProjectileJson(ReadProjectile(file)) || !JsonHelper::ReplaceWithBackup(file, data))
        throw std::runtime_error("Cannot save projectile. Check for external changes.");
}
} // namespace toy::kit
