#include "KitWorld/Light/LocalLightRuntime.h"
#include "KitWorld/Effect/EffectActorRuntime.h"
#include "KitWorld/Particle/ParticleRuntime.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Engine/Core/Actor.h"
namespace toy::kit {

EffectAttachment AttachEffect(Actor& actor, const EffectActorDesc& desc, bool play)
{
    desc.Validate();
    actor.SetScale(desc.scale);
    EffectAttachment result;
    if (desc.particle)
    {
        auto definition = *desc.particle;
        if (desc.light)
        {
            definition.light = desc.light;
        }
        result.particle = AttachParticle(actor, definition, {}, nullptr, play);
    }
    else if (desc.light && desc.light->enabled)
    {
        result.light = ApplyLocalLight(actor, *desc.light);
        result.light->SetEnabled(play);
    }
    return result;
}

void EffectAttachment::SetVisible(bool visible) const
{
    if (particle)
    {
        if (visible)
        {
            particle->Play();
        }
        else
        {
            particle->Clear();
        }
    }
    if (light)
    {
        light->SetEnabled(visible);
    }
}

} // namespace toy::kit
