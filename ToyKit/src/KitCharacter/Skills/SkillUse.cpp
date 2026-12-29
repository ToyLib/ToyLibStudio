#include "KitCharacter/Skills/SkillUse.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Actions/AttackAction.h"
#include <utility>

namespace toy::kit::skill_use {
SkillUseResult CanUseFromMenu(const runtime::CharacterRuntime& player, const std::string& id, const Character& target)
{
    const auto& skills = player.Skills();
    const auto skill = std::ranges::find(skills, id, &SkillDesc::id);
    if (skill == skills.end())
    {
        return SkillUseResult::NotLearned;
    }
    if (!skill->usableFromMenu)
    {
        return SkillUseResult::NotUsableFromMenu;
    }
    if (!player.GetBody().IsActive() || player.GetBody().IsDefeated() || !target.IsActive())
    {
        return SkillUseResult::InvalidTarget;
    }
    if (!player.Actions().Active().empty() || player.GetBody().IsAttacking())
    {
        return SkillUseResult::Busy;
    }
    switch (effect::CanApply(skill->effects, target))
    {
    case effect::Result::InvalidTarget: return SkillUseResult::InvalidTarget;
    case effect::Result::InvalidEffects: return SkillUseResult::NotUsableFromMenu;
    case effect::Result::NoEffect: return SkillUseResult::NoEffect;
    case effect::Result::Success: break;
    }
    if (skill->resource.empty() && skill->cost == 0 && skill->cooldown == 0)
    {
        return SkillUseResult::Success;
    }
    const auto resource = player.Resource(skill->resource).lock();
    if (!resource)
    {
        return SkillUseResult::InsufficientResource;
    }
    if (!resource->cooldown.IsReady())
    {
        return SkillUseResult::CoolingDown;
    }
    if (!resource->CanUse(skill->cost, skill->cooldown))
    {
        return SkillUseResult::InsufficientResource;
    }
    return SkillUseResult::Success;
}

SkillUseReport UseFromMenu(runtime::CharacterRuntime& player, const std::string& id, Character& target)
{
    const auto result = CanUseFromMenu(player, id, target);
    if (result != SkillUseResult::Success)
    {
        return {result};
    }
    const auto& skill = *std::ranges::find(player.Skills(), id, &SkillDesc::id);
    SkillUseReport report{SkillUseResult::NoEffect};
    auto apply = [&] {
        auto applied = effect::Apply(skill.effects, target);
        if (applied.result != effect::Result::Success)
        {
            return false;
        }
        report = {SkillUseResult::Success, std::move(applied.effects)};
        return true;
    };
    if (skill.resource.empty())
    {
        apply();
    }
    else if (auto resource = player.SkillResource(skill.resource).lock())
    {
        resource->TryUse(skill.cost, skill.cooldown, apply);
    }
    if (report.result == SkillUseResult::Success && skill.type == SkillType::Heal)
    {
        player.RequestEffect(skill.projectile, target.GetTargetHandle());
    }
    return report;
}
} // namespace toy::kit::skill_use
