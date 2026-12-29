#pragma once
#include "CastAction.h"
#include "KitGameplay/GameplayEffect.h"
#include "KitProjectile/ProjectileEffect.h"

namespace toy::kit {

template<class Context>
class HealAction final : public CastAction<Context>
{
public:
    std::string Description() const override { return "回復"; }

private:
    bool CanCast(const Character& actor) const override
    {
        return effect::CanApply(this->State().skill.effects, actor) == effect::Result::Success;
    }

    void OnActivate(Character& actor) override
    {
        auto& [player, skill] = this->State();
        const auto report = effect::Apply(skill.effects, actor);
        if (report.result != effect::Result::Success)
        {
            return;
        }
        if (auto visual = player.CreateEffect(skill.projectile, actor.GetPosition()))
        {
            player.effects.push_back(std::move(visual));
        }
    }
};

} // namespace toy::kit
