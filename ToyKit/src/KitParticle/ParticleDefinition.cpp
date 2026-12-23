#include "KitCore/ProjectPaths.h"
#include "Utils/Log.h"
#include "KitParticle/ParticleJson.h"
#include "KitLight/LocalLightJson.h"
#include "Graphics/Light/SpotLightComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Asset/AssetManager.h"
#include "KitStudio/GearPaths.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include <fstream>
#include <cmath>
#include "../JsonKeys.h"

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
    detail::CheckKeys(j, {"format", "id", "texture", "light", "mode", "maxParticles", "particleLife", "componentLife",
                          "size", "spawnRatePerSec", "spawnRampSec", "spread", "gravity", "lift", "opacity", "tint",
                          "emitterOffset", "fieldExtent", "wind", "additiveBlend", "warmStart", "respawnTop"});
    ParticleDefinition p;
    p.id = j.at("id").get<std::string>();
    ValidateId(p.id);
    p.texture = j.at("texture").get<std::string>();
    const fs::path path(p.texture);
    Check(p.texture.starts_with(GearPaths::Prefix(GearPaths::Textures)) && path.has_filename() &&
          path.lexically_normal() == path && p.texture.find_first_of("\\:") == std::string::npos &&
          p.texture.find('\0') == std::string::npos, "Invalid particle texture");
    if (j.contains("light")) p.light = j.at("light").get<LocalLightDesc>();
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
    if (!r.useLight) j["useLight"] = false;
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

std::string ParticleJson(const ParticleDefinition& p)
{
    const auto& d = p.desc;
    Check(d.IsValid(), "Invalid particle settings");
    Json result{
        {"format","ToyKit.Particle.1"},{"id",p.id},{"texture",p.texture},{"mode",ParticleModes[int(d.mode)]},
        {"maxParticles",d.emission.capacity},{"particleLife",d.particle.lifetime},{"componentLife",d.emission.duration},
        {"size",d.particle.size},{"spawnRatePerSec",d.emission.rate},{"spawnRampSec",d.emission.ramp},
        {"gravity",d.motion.gravity},{"spread",d.motion.spread},{"lift",d.motion.lift},{"warmStart",d.emission.warmStart},
        {"additiveBlend",d.render.additive},{"tint",XYZ(d.render.tint)},{"opacity",d.render.opacity},
        {"emitterOffset",XYZ(d.emission.offset)},{"wind",XYZ(d.motion.wind)},{"fieldExtent",XYZ(d.field.extent)},
        {"respawnTop",d.field.respawnTop}
    };
    if (p.light) result["light"] = *p.light;
    return result.dump(2);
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
    if (!GearPaths::IsManaged(*app.GetAssetManager()))
    {
        return ids;
    }
    const GearPaths paths(ProjectPaths::Base(*app.GetAssetManager()));
    for (const auto& file : paths.Files(GearPaths::Particles,{".json"}))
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
        Check(GearPaths::IsManaged(*app.GetAssetManager()), "Particle requires a KitGear project");
        const fs::path assets(ProjectPaths::Base(*app.GetAssetManager()));
        const GearPaths paths(assets);
        auto file = paths.Directory(GearPaths::Particles) / (id + ".json");
        if (!fs::exists(file))
        {
            for (const auto& rel : paths.Files(GearPaths::Particles,{".json"}))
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

namespace {
// 光源は粒子単位で所有する。Emitter の実際の座標と再生状態を描画時に参照し、
// Stop 後の残存期間、Pause、Clear、カメラ追従に別のタイマーや更新処理を持たせない。
template<class Base>
class EmitterLight final : public Base
{
public:
    explicit EmitterLight(ParticleComponent& effect) : Base(effect.GetOwner()), mEffect(effect) {}

    bool IsEnabled() const override
    {
        return Base::IsEnabled() && mEffect.IsVisible() && mEffect.Emitter().Visible();
    }
    Vector3 GetPosition() const override
    {
        return mEffect.GetEmitterPosition() +
               Vector3::Transform(this->GetLocalOffset(), this->GetOwner()->GetWorldTransform(), 0.f);
    }
private:
    ParticleComponent& mEffect;
};

class ParticleAttachment final : public ParticleComponent
{
public:
    using ParticleComponent::ParticleComponent;
    void SetLight(const std::optional<LocalLightDesc>& light, const ParticleRef& ref)
    {
        if (!light || !ref.useLight)
        {
            mLight.reset();
            return;
        }
        const bool spot = light->type == LocalLightType::Spot;
        if (!mLight || spot != (dynamic_cast<SpotLightComponent*>(mLight.get()) != nullptr))
        {
            mLight.reset();
            if (spot) mLight = std::make_unique<EmitterLight<SpotLightComponent>>(*this);
            else mLight = std::make_unique<EmitterLight<PointLightComponent>>(*this);
        }
        auto d = *light;
        d.position *= ref.scale;
        d.target *= ref.scale;
        ConfigureLocalLight(*mLight, d);
    }
private:
    std::unique_ptr<PointLightComponent> mLight;
};
}

//=============================================================================
// パーティクルの取り付け
//  同じ Actor のコンポーネントだけを再利用できる。
//  定義内の位置と大きさに配置倍率を適用してから、配置先のオフセットを加える。
//=============================================================================
ParticleComponent* ParticleDefinition::Attach(Actor& actor, const ParticleRef& ref, ParticleComponent* reuse, bool play) const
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
    auto* effect = dynamic_cast<ParticleAttachment*>(reuse);
    if (reuse && !effect) return nullptr;
    if (!effect) effect = actor.CreateComponent<ParticleAttachment>();
    effect->SetLight(light, ref);
    effect->SetTexture(tex);
    effect->Configure(d);
    if (play) effect->Play();
    return effect;
}
}
