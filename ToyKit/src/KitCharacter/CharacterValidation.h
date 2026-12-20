#pragma once

#include "KitCharacter/CharacterDesc.h"
#include <stdexcept>

namespace toy::kit::detail {

inline void ValidateCollider(const Collider& box)
{
    for (size_t i = 0; i < box.offset.size(); ++i)
    {
        if (!(box.offset[i] >= -20.f && box.offset[i] <= 20.f &&
              box.scale[i] >= .01f && box.scale[i] <= 10.f))
        {
            throw std::runtime_error("Invalid character collider offset or scale.");
        }
    }
}

inline void ValidateCharacterBody(const CharacterDesc& desc)
{
    const auto requirement = CombatRequirementFor(desc.role);
    const auto* role = character::RoleNames[static_cast<int>(desc.role)];
    if (requirement == CombatRequirement::Required && !desc.combat)
    {
        throw std::invalid_argument(std::string(role) + " requires combat");
    }
    if (requirement == CombatRequirement::Forbidden && desc.combat)
    {
        throw std::invalid_argument(std::string(role) + " does not allow combat");
    }
    if (desc.player)
    {
        if (desc.role != CharacterRole::Player)
        {
            throw std::invalid_argument(std::string(role) + " does not allow player settings");
        }
        const auto& control = *desc.player;
        if (!(control.breakDistance >= 1.f && control.breakDistance <= 100.f &&
              control.lostGraceSec >= 0.f && control.lostGraceSec <= 5.f))
        {
            throw std::runtime_error("Invalid lock-on distance or grace period.");
        }
        for (const auto& binding : character::PlayerMotionBindings)
        {
            if (const auto clip = control.motions.*binding.setting; clip && *clip < 0)
            {
                throw std::runtime_error("Invalid player motion clip.");
            }
        }
    }
    ValidateCollider(desc.body);
    if (desc.combat)
    {
        ValidateCollider(desc.combat->attack);
        const auto& kb = desc.combat->knockback;
        if (!(kb.distance >= 0.f && kb.distance <= 20.f && kb.duration >= .01f && kb.duration <= 5.f))
        {
            throw std::runtime_error("Invalid knockback distance or duration.");
        }
    }
}

} // namespace toy::kit::detail
