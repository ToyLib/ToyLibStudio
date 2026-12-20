#include "KitCore/ProjectPaths.h"
#include "Utils/Log.h"
#include "KitParticle/ParticleJson.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Asset/AssetManager.h"
#include "KitStudio/StudioPaths.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include <fstream>
#include <cmath>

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
    Check(!id.empty() && std::isalpha((unsigned char)id.front()) &&
          std::all_of(id.begin(), id.end(), [](unsigned char c){ return std::isalnum(c) || c == '_'; }) &&
          id.find("__") == std::string::npos, "Invalid particle ID");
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

ParticleDefinition Decode(const Json& j)
{
    Check(j.at("format") == "ToyKit.Particle.1", "Unsupported particle format");
    ParticleDefinition p;
    p.id = j.at("id").get<std::string>();
    ValidateId(p.id);
    p.texture = j.at("texture").get<std::string>();
    const fs::path path(p.texture);
    Check(p.texture.starts_with(StudioPaths::Prefix(StudioPaths::Textures)) && path.has_filename() &&
          path.lexically_normal() == path && p.texture.find_first_of("\\:") == std::string::npos &&
          p.texture.find('\0') == std::string::npos, "Invalid particle texture");
    auto& d = p.desc;
    const auto mode = std::find(std::begin(ParticleModes), std::end(ParticleModes), j.at("mode").get<std::string>());
    Check(mode != std::end(ParticleModes), "Unknown particle mode");
    d.mode = ParticleMode(mode - std::begin(ParticleModes));
    const auto& n = j.at("maxParticles");
    Check(n.is_number_integer() && n >= 1 && n <= 65536, "Invalid particle count");
    d.emission.capacity = n.get<uint32_t>();
    auto number = [&](const char* key, float min = 0.f) {
        const auto& value = j.at(key);
        Check(value.is_number() && std::isfinite(value.get<float>()) && value.get<float>() >= min, key);
        return value.get<float>();
    };
    d.emission.duration = number("componentLife");
    d.particle.lifetime = number("particleLife", .01f);
    d.particle.size = number("size", .01f);
    d.emission.rate = number("spawnRatePerSec");
    d.emission.ramp = number("spawnRampSec");
    d.motion.spread = number("spread");
    d.motion.gravity = number("gravity");
    d.motion.lift = number("lift");
    d.render.opacity = number("opacity");
    Check(d.render.opacity <= 1, "Invalid opacity");
    d.render.tint = Vector(j.at("tint"));
    d.emission.offset = Vector(j.at("emitterOffset"));
    d.field.extent = Vector(j.at("fieldExtent"));
    Check(d.field.extent.x > 0 && d.field.extent.y > 0 && d.field.extent.z > 0, "Invalid field extent");
    d.motion.wind = Vector(j.at("wind"));
    d.render.additive = j.at("additiveBlend").get<bool>();
    d.emission.warmStart = j.at("warmStart").get<bool>();
    d.field.respawnTop = j.at("respawnTop").get<bool>();
    Check(d.IsValid(), "Invalid particle settings");
    return p;
}
}

void to_json(Json& j, const ParticleRef& r)
{
    j = {{"type",r.type},{"offset",XYZ(r.offset)},{"scale",r.scale}};
    if (r.followCamera)
    {
        j["followCamera"] = true;
    }
}

void from_json(const Json& j, ParticleRef& r)
{
    r.type = j.at("type").get<std::string>();
    ValidateId(r.type);
    r.offset = Vector(j.value("offset", XYZ(Vector3::Zero)));
    r.scale = j.value("scale",1.f);
    Check(std::isfinite(r.scale) && r.scale > 0, "Invalid particle scale");
    r.followCamera = j.value("followCamera",false);
}

std::string ParticleJson(const ParticleDefinition& p)
{
    const auto& d = p.desc;
    Check(d.IsValid(), "Invalid particle settings");
    return Json{
        {"format","ToyKit.Particle.1"},{"id",p.id},{"texture",p.texture},{"mode",ParticleModes[int(d.mode)]},
        {"maxParticles",d.emission.capacity},{"particleLife",d.particle.lifetime},{"componentLife",d.emission.duration},
        {"size",d.particle.size},{"spawnRatePerSec",d.emission.rate},{"spawnRampSec",d.emission.ramp},
        {"gravity",d.motion.gravity},{"spread",d.motion.spread},{"lift",d.motion.lift},{"warmStart",d.emission.warmStart},
        {"additiveBlend",d.render.additive},{"tint",XYZ(d.render.tint)},{"opacity",d.render.opacity},
        {"emitterOffset",XYZ(d.emission.offset)},{"wind",XYZ(d.motion.wind)},{"fieldExtent",XYZ(d.field.extent)},
        {"respawnTop",d.field.respawnTop}
    }.dump(2);
}

ParticleDefinition ReadParticle(const fs::path& file)
{
    std::ifstream in(file);
    auto p = Decode(Json::parse(in));
    Check(p.id == file.stem(), "Particle ID must match filename");
    return p;
}

void SaveParticle(const fs::path& file, const ParticleDefinition& p, const std::string& original)
{
    auto data = Json::parse(ParticleJson(p));
    Check(Decode(data).id == file.stem(), "Particle ID must match filename");
    if (original.empty())
    {
        Check(JsonHelper::CreateNewFile(file,data), "Cannot create particle");
    }
    else
    {
        Check(original == ParticleJson(ReadParticle(file)), "File changed on disk. Reload or Save As.");
        Check(JsonHelper::ReplaceWithBackup(file,data), "Backup or save failed");
    }
}

std::vector<std::string> ParticleIds(Application& app)
{
    std::vector<std::string> ids;
    if (!StudioPaths::IsManaged(*app.GetAssetManager()))
    {
        return ids;
    }
    const StudioPaths paths(ProjectPaths::Base(*app.GetAssetManager()));
    for (const auto& file : paths.Files(StudioPaths::Particles,{".json"}))
    {
        try
        {
            const auto id = ReadParticle(paths.Resolve(file)).id;
            if (std::find(ids.begin(), ids.end(), id) == ids.end())
            {
                ids.push_back(id);
            }
        }
        catch (const std::exception& e)
        {
            toy::LogError("%s: %s", file.c_str(), e.what());
        }
    }
    return ids;
}

// 標準の保存先に見つからない場合は、サブフォルダーも含めて同じ ID の定義を探す。
ParticleDefinition LoadParticle(Application& app, const std::string& id)
{
    try
    {
        ValidateId(id);
        Check(StudioPaths::IsManaged(*app.GetAssetManager()), "Particle requires a Studio project");
        const fs::path assets(ProjectPaths::Base(*app.GetAssetManager()));
        const StudioPaths paths(assets);
        auto file = paths.Directory(StudioPaths::Particles) / (id + ".json");
        if (!fs::exists(file))
        {
            for (const auto& rel : paths.Files(StudioPaths::Particles,{".json"}))
            {
                if (fs::path(rel).stem() == id)
                {
                    file = paths.Resolve(rel);
                    break;
                }
            }
        }
        return ReadParticle(file);
    }
    catch (const std::exception& e)
    {
        toy::LogError("Particle %s: %s",id.c_str(),e.what());
        return {};
    }
}

//=============================================================================
// パーティクルの取り付け
//  同じ Actor のコンポーネントだけを再利用できる。
//  定義内の位置と大きさに配置倍率を適用してから、配置先のオフセットを加える。
//=============================================================================
ParticleComponent* ParticleDefinition::Attach(Actor& actor, const ParticleRef& ref, ParticleComponent* reuse) const
{
    if (texture.empty() || (reuse && reuse->GetOwner() != &actor))
    {
        return nullptr;
    }
    const auto [textureMount, textureRelative] = actor.GetApp()->GetAssetManager()->SplitPath(texture);
    auto tex = actor.GetApp()->GetAssetManager()->GetTexture(textureMount, textureRelative);
    if (!tex)
    {
        return nullptr;
    }
    // 定義を共有する他の配置に影響しないよう、倍率とオフセットはコピーに適用する。
    // 配置側の位置はそのまま使い、定義側の相対位置だけを拡大・縮小する。
    auto d = desc;
    d.emission.worldSpaceOffset = true;
    d.field.followCamera = ref.followCamera;
    d.particle.size *= ref.scale;
    d.field.extent = d.field.extent * ref.scale;
    d.emission.offset = ref.offset + d.emission.offset * ref.scale;
    if (!d.IsValid())
    {
        return nullptr;
    }
    auto* effect = reuse ? reuse : actor.CreateComponent<ParticleComponent>();
    effect->SetTexture(tex);
    effect->Configure(d);
    effect->Play();
    return effect;
}
}
