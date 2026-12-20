#pragma once

#include "KitCharacter/CharacterDesc.h"
#include <stdexcept>

namespace toy::kit::detail {

inline void ValidateCharacterRole(const CharacterDesc& desc)
{
    const auto requirement = CombatRequirementFor(desc.role);
    const auto* role = character::RoleNames[static_cast<int>(desc.role)];
    if (requirement == CombatRequirement::Required && !desc.combat.enabled)
    {
        throw std::invalid_argument(std::string(role) + " requires combat");
    }
    if (requirement == CombatRequirement::Forbidden && desc.combat.enabled)
    {
        throw std::invalid_argument(std::string(role) + " does not allow combat");
    }
}

} // namespace toy::kit::detail
