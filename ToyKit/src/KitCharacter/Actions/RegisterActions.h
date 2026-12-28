#pragma once
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {

void RegisterCommonActions(CharacterRegistry& registry, const CharacterDesc& data);
void RegisterPlayerActions(CharacterRegistry& registry, const CharacterDesc& data);
void RegisterCombatActions(CharacterRegistry& registry, const CharacterDesc& data);

} // namespace toy::kit::runtime
