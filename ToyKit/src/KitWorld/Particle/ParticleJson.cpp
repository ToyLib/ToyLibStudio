#include "ParticleCodec.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "../../JsonDocument.h"
#include "Utils/Log.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "../Light/LocalLightCodec.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <fstream>
#include <limits>
#include <algorithm>
#include <cmath>
#include "../../JsonKeys.h"

namespace toy::kit {
namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {
void Check(bool valid, const char* field)
{
    if (!valid)
    {
        throw std::invalid_argument(field);
    }
}

void ValidateId(const std::string& id)
{
    Check(DefinitionPaths::ValidId(id), "Invalid particle ID");
}

Json XYZ(Vector3 v) { return {v.x,v.y,v.z}; }

Vector3 Vector(const Json& j)
{
    Check(j.is_array() && j.size() == 3, "Expected XYZ");
    for (auto& v : j)
    {
        Check(v.is_number() && std::isfinite(v.get<float>()), "Invalid vector");
    }
    return Vector3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

ParticleEffectDesc Decode(const Json& j)
{
    Check(j.at("format") == "ToyKit.Particle.1", "Unsupported particle format");
    detail::CheckKeys(j, {"format", "id", "texture", "light", "mode", "maxParticles", "particleLife", "componentLife",
                          "size", "spawnRatePerSec", "spawnRampSec", "spread", "gravity", "lift", "opacity", "tint",
                          "emitterOffset", "fieldExtent", "wind", "additiveBlend", "warmStart", "respawnTop"});
    ParticleEffectDesc p;
    p.id = j.at("id").get<std::string>();
    p.texture = j.at("texture").get<std::string>();
    if (j.contains("light"))
    {
        p.light = j.at("light").get<LocalLightDesc>();
    }
    auto& d = p.desc;
    const auto mode = std::find(std::begin(ParticleModes), std::end(ParticleModes), j.at("mode").get<std::string>());
    Check(mode != std::end(ParticleModes), "Unknown particle mode");
    d.mode = ParticleMode(mode - std::begin(ParticleModes));
    const auto& n = j.at("maxParticles");
    Check(n.is_number_integer() && n >= 0 && n <= std::numeric_limits<uint32_t>::max(), "Invalid particle count");
    d.emission.capacity = n.get<uint32_t>();
    auto number = [&](const char* key) {
        const auto& value = j.at(key);
        Check(value.is_number(), key);
        return value.get<float>();
    };
    d.emission.duration = number("componentLife");
    d.particle.lifetime = number("particleLife");
    d.particle.size = number("size");
    d.emission.rate = number("spawnRatePerSec");
    d.emission.ramp = number("spawnRampSec");
    d.motion.spread = number("spread");
    d.motion.gravity = number("gravity");
    d.motion.lift = number("lift");
    d.render.opacity = number("opacity");
    d.render.tint = Vector(j.at("tint"));
    d.emission.offset = Vector(j.at("emitterOffset"));
    d.field.extent = Vector(j.at("fieldExtent"));
    d.motion.wind = Vector(j.at("wind"));
    d.render.additive = j.at("additiveBlend").get<bool>();
    d.emission.warmStart = j.at("warmStart").get<bool>();
    d.field.respawnTop = j.at("respawnTop").get<bool>();
    p.Validate();
    return p;
}
}

void to_json(Json& j, const ParticleRef& r)
{
    j = {{"type",r.type},{"offset",XYZ(r.offset)},{"scale",r.scale}};
    if (!r.useLight)
    {
        j["useLight"] = false;
    }
    if (r.followCamera)
    {
        j["followCamera"] = true;
    }
}

void from_json(const Json& j, ParticleRef& r)
{
    detail::CheckKeys(j, {"type", "offset", "scale", "useLight", "followCamera"});
    r.type = j.at("type").get<std::string>();
    ValidateId(r.type);
    r.offset = Vector(j.value("offset", XYZ(Vector3::Zero)));
    r.scale = j.value("scale",1.f);
    Check(std::isfinite(r.scale) && r.scale > 0, "Invalid particle scale");
    r.useLight = j.value("useLight", true);
    r.followCamera = j.value("followCamera",false);
}

void from_json(const Json& j, ParticleEffectDesc& p)
{
    p = Decode(j);
}

void to_json(Json& result, const ParticleEffectDesc& p)
{
    const auto& d = p.desc;
    p.Validate();
    result = Json{
        {"format","ToyKit.Particle.1"},{"id",p.id},{"texture",p.texture},{"mode",ParticleModes[int(d.mode)]},
        {"maxParticles",d.emission.capacity},{"particleLife",d.particle.lifetime},{"componentLife",d.emission.duration},
        {"size",d.particle.size},{"spawnRatePerSec",d.emission.rate},{"spawnRampSec",d.emission.ramp},
        {"gravity",d.motion.gravity},{"spread",d.motion.spread},{"lift",d.motion.lift},{"warmStart",d.emission.warmStart},
        {"additiveBlend",d.render.additive},{"tint",XYZ(d.render.tint)},{"opacity",d.render.opacity},
        {"emitterOffset",XYZ(d.emission.offset)},{"wind",XYZ(d.motion.wind)},{"fieldExtent",XYZ(d.field.extent)},
        {"respawnTop",d.field.respawnTop}
    };
    if (p.light)
    {
        result["light"] = *p.light;
    }
}

std::string ParticleJson(const ParticleEffectDesc& p)
{
    return Json(p).dump(2);
}

ParticleEffectDesc ReadParticle(const fs::path& file)
{
    std::ifstream in(file);
    auto p = Decode(Json::parse(in));
    Check(p.id == file.stem(), "Particle ID must match filename");
    return p;
}

void SaveParticle(const DefinitionPaths& paths, const fs::path& file, const ParticleEffectDesc& p, const ParticleEffectDesc* original)
{
    paths.RequireJsonFile(DefinitionPaths::Particles, file, p.id);
    auto data = Json(p);
    detail::SaveDefinition(file, data, original, ReadParticle, [](const auto& value) {
        return Json(value);
    });
}

std::vector<std::string> ListParticleIds(const DefinitionPaths& paths)
{
    std::vector<std::string> ids;
    for (const auto& [id, particle] : ReadParticleCatalog(paths))
    {
        ids.push_back(id);
    }
    return ids;
}

ParticleCatalog ReadParticleCatalog(const DefinitionPaths& paths,
    const std::function<void(const std::string&, const std::string&, const std::string&)>& onError)
{
    ParticleCatalog catalog;
    if (!paths.Enabled())
    {
        return catalog;
    }

    const DefinitionFiles files(paths, DefinitionPaths::Particles);
    for (const auto& [id, file] : files.Entries())
    {
        try
        {
            catalog.emplace(id, ReadParticle(paths.JsonSource(DefinitionPaths::Particles, files.Require(id))));
        }
        catch (const std::exception& e)
        {
            if (onError)
            {
                onError(id, file, e.what());
            }
            toy::LogError("Particle %s: %s", id.c_str(), e.what());
        }
    }
    return catalog;
}

// 一覧と同じ規則で ID を解決する。
ParticleEffectDesc LoadParticle(const DefinitionPaths& paths, const std::string& id)
{
    try
    {
        ValidateId(id);
        Check(paths.Enabled(), "Particle requires a definitions mount");
        const DefinitionFiles files(paths, DefinitionPaths::Particles);
        return ReadParticle(paths.JsonSource(DefinitionPaths::Particles, files.Require(id)));
    }
    catch (const std::exception& e)
    {
        toy::LogError("Particle %s: %s",id.c_str(),e.what());
        return {};
    }
}

ParticleEffectDesc ParseParticle(const std::string& json)
{
    return Decode(Json::parse(json));
}
}
