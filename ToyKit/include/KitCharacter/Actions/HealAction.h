#pragma once
#include "CastAction.h"
#include "KitCharacter/Health.h"
#include "KitProjectile/ProjectileEffect.h"

namespace toy::kit {

template<class Context>
class HealAction final : public CastAction<Context>
{
public:
    std::string Description() const override { return "回復"; }

private:
    void OnActivate(Character& actor) override
    {
        auto& [player, skill] = this->State();
        health::Heal(actor, skill.amount);
        const auto& [asset, particles] = player.assets.at(skill.projectile);
        player.effects.push_back(std::make_unique<ProjectileEffect>(
            *player.app, asset, particles.flight, actor.GetPosition()));
    }
};

} // namespace toy::kit
