#pragma once
#include "KitWorld/Effect/EffectActorDesc.h"

namespace toy {
class Actor;
class ParticleComponent;
class PointLightComponent;
}

namespace toy::kit {

// 非所有。粒子の付属光は粒子の再生状態に従うため、単独光のときだけ light を保持する。
struct EffectAttachment
{
    ParticleComponent* particle{};
    PointLightComponent* light{};
    void SetVisible(bool visible) const;
};

EffectAttachment AttachEffect(Actor& actor, const EffectActorDesc& desc, bool play = true);
}
