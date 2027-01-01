#include "KitWorld/Effect/EffectActorJson.h"
#include "../Particle/ParticleCodec.h"
#include "../Light/LocalLightCodec.h"
#include "../../JsonKeys.h"

namespace toy::kit {
using Json = nlohmann::json;

EffectActorDesc ParseEffectActor(const std::string& json)
{
    const auto j = Json::parse(json);
    detail::CheckKeys(j, {"format", "scale", "particle", "light"});
    if (j.at("format") != "ToyKit.EffectActor.1" || !j.at("scale").is_number())
    {
        throw std::invalid_argument("Invalid effect actor");
    }
    EffectActorDesc desc;
    desc.scale = j.at("scale").get<float>();
    if (j.contains("particle"))
    {
        desc.particle = j.at("particle").get<ParticleEffectDesc>();
    }
    if (j.contains("light"))
    {
        desc.light = j.at("light").get<LocalLightDesc>();
    }
    desc.Validate();
    return desc;
}

std::string EffectActorJson(const EffectActorDesc& desc)
{
    desc.Validate();
    Json j{{"format", "ToyKit.EffectActor.1"}, {"scale", desc.scale}};
    if (desc.particle)
    {
        j["particle"] = *desc.particle;
    }
    if (desc.light)
    {
        j["light"] = *desc.light;
    }
    return j.dump(2);
}
}
