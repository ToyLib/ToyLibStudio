#include "KitCharacter/Skills/SkillUse.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Actions/AttackAction.h"

namespace toy::kit::skill_use {
SkillUseResult CanUseFromMenu(const runtime::CharacterRuntime& player, const std::string& id, const Character& target)
{
    const auto& skills = player.Skills();
    const auto skill = std::ranges::find(skills, id, &SkillDesc::id);
    if (skill == skills.end())
    {
        return SkillUseResult::NotLearned;
    }
    if (!skill->usableFromMenu || skill->category != SkillCategory::Magic || skill->type != SkillType::Heal)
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
    const auto resource = player.resources.at(skill.resource).lock();
    int healed = 0;
    if (!resource || !resource->TryUse(skill.cost, skill.cooldown, [&] {
        const auto report = effect::Apply(skill.effects, target);
        healed = report.healed;
        return report.result == effect::Result::Success;
    }))
    {
        return {SkillUseResult::NoEffect};
    }
    return {SkillUseResult::Success, healed};
}
} // namespace toy::kit::skill_use
