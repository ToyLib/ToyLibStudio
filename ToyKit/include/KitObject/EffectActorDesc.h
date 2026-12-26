#pragma once
#include "KitParticle/ParticleEffectDesc.h"
#include <optional>

namespace toy {
class Actor;
class ParticleComponent;
class PointLightComponent;
}

namespace toy::kit {

// 非所有。粒子の付属光は粒子の再生状態に従うため、単独光のときだけ light を保持する。
struct EffectAttachment
{
    ParticleComponent* particle {};
    PointLightComponent* light {};
    void SetVisible(bool visible) const;
};

struct EffectActorDesc
{
    std::optional<ParticleEffectDesc> particle;
    // 指定時は粒子の付属光を置き換える。enabled=false で明示的に消灯。
    std::optional<LocalLightDesc> light;
    float scale { 1.f };

    EffectAttachment Attach(Actor& actor, bool play = true) const;
};

} // namespace toy::kit
