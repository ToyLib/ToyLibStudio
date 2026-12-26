#include "KitProjectile/ProjectileJson.h"
#include "KitParticle/ParticleJson.h"
#include "../JsonDocument.h"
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
    const auto dir = paths.Directory(DefinitionPaths::Projectiles);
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

fs::path ProjectileScriptPath(const DefinitionPaths& paths, const std::string& name)
{
    ProjectileDesc::ValidateScriptName(name);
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

ProjectileParticles LoadProjectileParticles(const DefinitionPaths& paths, const ProjectileDesc& desc)
{
    desc.Validate();
    auto require = [&](const std::string& id) {
        auto particle = LoadParticle(paths, id);
        if (particle.id.empty()) throw std::runtime_error("Missing particle: " + id);
        return particle;
    };
    ProjectileParticles result;
    result.flight = require(desc.particle);
    if (desc.impact && !desc.impact->particle.empty()) result.impact = require(desc.impact->particle);
    return result;
}

static ProjectileAsset Resolve(const DefinitionPaths& paths, const ProjectileDesc& desc)
{
    ProjectileAsset asset;
    asset.desc = desc;
    if (!desc.individualScript.empty()) asset.individualSource = ReadProjectileScript(paths, desc.individualScript);
    if (!desc.groupScript.empty()) asset.groupSource = ReadProjectileScript(paths, desc.groupScript);
    asset.Validate();
    return asset;
}

std::string ProjectileJson(const ProjectileDesc& d)
{
    d.Validate();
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

static ProjectileDesc Decode(const Json& j)
{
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
        if (!o.at("count").is_number_integer() || o.at("count") < 0 ||
            o.at("count") > std::numeric_limits<int>::max())
            throw std::invalid_argument("Invalid projectile count");
        d.orbit = OrbitDesc{o.at("count").get<int>(), Number(o,"radius"), Number(o,"orbitSec"),
                            Number(o,"intervalSec"), Number(o,"startDeg"), Number(o,"arcDeg"), o.at("radial").get<bool>(),
                            o.contains("startHeight") ? Number(o,"startHeight") : 0.f};
    }
    d.Validate();
    return d;
}

ProjectileDesc ParseProjectile(const std::string& json)
{
    return Decode(Json::parse(json));
}

ProjectileDesc ReadProjectile(const fs::path& file)
{
    std::ifstream input(file);
    return Decode(Json::parse(input));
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
