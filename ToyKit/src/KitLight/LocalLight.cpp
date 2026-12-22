#include "KitLight/LocalLightJson.h"
#include "../JsonKeys.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Light/SpotLightComponent.h"
#include <cmath>

namespace toy::kit {

bool LocalLightDesc::IsValid() const
{
    auto finite = [](Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
    auto nonnegative = [](float f) { return std::isfinite(f) && f >= 0; };
    return finite(position) && finite(target) && finite(color) && color.x >= 0 && color.y >= 0 && color.z >= 0 &&
           nonnegative(intensity) && nonnegative(radius) && nonnegative(constant) && constant >= .001f &&
           nonnegative(linear) && nonnegative(quadratic) && innerAngle >= 0 && innerAngle <= outerAngle &&
           outerAngle <= 90 && (type == LocalLightType::Point ||
           (type == LocalLightType::Spot && (target - position).LengthSq() > 1.e-8f));
}

void to_json(nlohmann::json& j, const LocalLightDesc& d)
{
    if (!d.IsValid()) throw std::invalid_argument("Invalid local light: " + d.name);
    auto vec = [](Vector3 v) { return nlohmann::json::array({v.x, v.y, v.z}); };
    j = {{"name", d.name}, {"type", d.type == LocalLightType::Spot ? "Spot" : "Point"},
         {"enabled", d.enabled}, {"position", vec(d.position)}, {"color", vec(d.color)},
         {"intensity", d.intensity}, {"radius", d.radius}, {"constant", d.constant},
         {"linear", d.linear}, {"quadratic", d.quadratic}};
    if (d.type == LocalLightType::Spot)
    {
        if (d.castShadow) j["castShadow"] = true;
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
    if (type == "Spot") d.type = LocalLightType::Spot;
    else if (type != "Point") throw std::invalid_argument("Invalid light type: " + type);
    auto vec = [&](const char* key, Vector3& v) {
        if (!j.contains(key)) return;
        const auto& a = j.at(key);
        if (!a.is_array() || a.size() != 3) throw std::invalid_argument(key);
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
    if (!d.IsValid()) throw std::invalid_argument("Invalid local light: " + d.name);
}

void ConfigureLocalLight(PointLightComponent& light, const LocalLightDesc& d)
{
    light.SetEnabled(d.enabled && d.IsValid());
    light.SetLocalOffset(d.position);
    light.SetColor(d.color);
    light.SetIntensity(d.intensity);
    light.SetRadius(d.radius);
    light.SetConstant(d.constant);
    light.SetLinear(d.linear);
    light.SetQuadratic(d.quadratic);
    if (auto* cone = dynamic_cast<SpotLightComponent*>(&light))
    {
        cone->SetLocalDirection(d.target - d.position);
        cone->SetCastShadow(d.castShadow);
        cone->SetConeAngles(d.innerAngle, d.outerAngle);
    }
}

PointLightComponent* ApplyLocalLight(Actor& actor, const LocalLightDesc& d, PointLightComponent* light)
{
    if (light && light->GetOwner() != &actor) throw std::invalid_argument("Light belongs to another actor");
    const bool spot = d.type == LocalLightType::Spot;
    if (light && spot != (dynamic_cast<SpotLightComponent*>(light) != nullptr))
    {
        actor.RemoveComponent(light);
        light = nullptr;
    }
    if (!light)
        light = spot ? actor.CreateComponent<SpotLightComponent>() : actor.CreateComponent<PointLightComponent>();
    ConfigureLocalLight(*light, d);
    return light;
}

void SyncLocalLights(Actor& actor, const std::vector<LocalLightDesc>& lights,
                     std::vector<PointLightComponent*>& slots)
{
    for (size_t i = lights.size(); i < slots.size(); ++i) actor.RemoveComponent(slots[i]);
    slots.resize(lights.size());
    for (size_t i = 0; i < lights.size(); ++i) slots[i] = ApplyLocalLight(actor, lights[i], slots[i]);
}
}
