#include "KitWorld/Light/LocalLightRuntime.h"
#include "Engine/Core/Actor.h"
#include "Graphics/Light/SpotLightComponent.h"
#include <cmath>

namespace toy::kit {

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
    if (light && light->GetOwner() != &actor)
    {
        throw std::invalid_argument("Light belongs to another actor");
    }
    const bool spot = d.type == LocalLightType::Spot;
    if (light && spot != (dynamic_cast<SpotLightComponent*>(light) != nullptr))
    {
        actor.RemoveComponent(light);
        light = nullptr;
    }
    if (!light)
    {
        light = spot ? actor.CreateComponent<SpotLightComponent>() : actor.CreateComponent<PointLightComponent>();
    }
    ConfigureLocalLight(*light, d);
    return light;
}

void SyncLocalLights(Actor& actor, const std::vector<LocalLightDesc>& lights,
                     std::vector<PointLightComponent*>& slots)
{
    for (size_t i = lights.size(); i < slots.size(); ++i)
    {
        actor.RemoveComponent(slots[i]);
    }
    slots.resize(lights.size());
    for (size_t i = 0; i < lights.size(); ++i)
    {
        slots[i] = ApplyLocalLight(actor, lights[i], slots[i]);
    }
}
}
