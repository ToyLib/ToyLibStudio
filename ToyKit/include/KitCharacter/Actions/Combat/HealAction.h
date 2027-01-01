#pragma once
#include "CastAction.h"
#include "KitGameplay/GameplayEffect.h"
#include "KitGameplay/Projectile/ProjectileEffect.h"

namespace toy::kit::runtime {
ActionSpec MakeCombatHeal(const CharacterDesc& data, const CombatHealDesc& heal);
}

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
        auto& [player, skill, clip] = this->State();
        const auto report = effect::Apply(skill.effects, actor);
        if (report.result != effect::Result::Success)
        {
            return;
        }
        player.mEffects.Request(skill.projectile, actor.GetTargetHandle());
    }
};

} // namespace toy::kit
