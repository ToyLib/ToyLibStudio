#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {

inline float MeleeReachFor(const Character& body, const Prefab& target, const character::CombatPersonality& style)
{
    return style.AttackStartRange(body.MeleeReach(target.GetBodyCollider()));
}

inline bool ValidActionTarget(const Prefab* target)
{
    return target && target->IsActive() && !target->IsDefeated();
}

} // namespace toy::kit::runtime
