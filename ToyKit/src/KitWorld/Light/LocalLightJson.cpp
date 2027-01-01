#include "KitWorld/Light/LocalLightJson.h"
#include "../../JsonKeys.h"
#include "LocalLightCodec.h"
namespace toy::kit {

void to_json(nlohmann::json& j, const LocalLightDesc& d)
{
    if (!d.IsValid())
    {
        throw std::invalid_argument("Invalid local light: " + d.name);
    }
    auto vec = [](Vector3 v) { return nlohmann::json::array({v.x, v.y, v.z}); };
    j = {{"name", d.name}, {"type", d.type == LocalLightType::Spot ? "Spot" : "Point"},
         {"enabled", d.enabled}, {"position", vec(d.position)}, {"color", vec(d.color)},
         {"intensity", d.intensity}, {"radius", d.radius}, {"constant", d.constant},
         {"linear", d.linear}, {"quadratic", d.quadratic}};
    if (d.type == LocalLightType::Spot)
    {
        if (d.castShadow)
        {
            j["castShadow"] = true;
        }
        j["target"] = vec(d.target);
        j["innerAngle"] = d.innerAngle;
        j["outerAngle"] = d.outerAngle;
    }
}

void from_json(const nlohmann::json& j, LocalLightDesc& d)
{
    detail::CheckKeys(j, {"name","type","enabled","position","target","color","intensity","radius",
                          "constant","linear","quadratic","innerAngle","outerAngle","castShadow"});
    d = LocalLightDesc{};
    const auto type = j.at("type").get<std::string>();
    if (type == "Spot")
    {
        d.type = LocalLightType::Spot;
    }
    else if (type != "Point")
    {
        throw std::invalid_argument("Invalid light type: " + type);
    }
    auto vec = [&](const char* key, Vector3& v) {
        if (!j.contains(key))
        {
            return;
        }
        const auto& a = j.at(key);
        if (!a.is_array() || a.size() != 3)
        {
            throw std::invalid_argument(key);
        }
        v = Vector3(a.at(0).get<float>(), a.at(1).get<float>(), a.at(2).get<float>());
    };
    vec("position", d.position);
    vec("target", d.target);
    vec("color", d.color);
    d.name = j.value("name", d.name);
    d.enabled = j.value("enabled", d.enabled);
    d.intensity = j.value("intensity", d.intensity);
    d.radius = j.value("radius", d.radius);
    d.constant = j.value("constant", d.constant);
    d.linear = j.value("linear", d.linear);
    d.quadratic = j.value("quadratic", d.quadratic);
    d.castShadow = d.type == LocalLightType::Spot && j.value("castShadow", false);
    d.innerAngle = j.value("innerAngle", d.innerAngle);
    d.outerAngle = j.value("outerAngle", d.outerAngle);
    if (!d.IsValid())
    {
        throw std::invalid_argument("Invalid local light: " + d.name);
    }
}

LocalLightDesc ParseLocalLight(const std::string& json)
{
    return nlohmann::json::parse(json).get<LocalLightDesc>();
}

std::string LocalLightJson(const LocalLightDesc& light)
{
    return nlohmann::json(light).dump(2);
}
}
