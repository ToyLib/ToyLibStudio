#pragma once
#include "KitCharacter/AttackAction.h"

namespace onitaiji {

using MagicObserver = std::weak_ptr<const toy::kit::runtime::AbilityResource>;
void RegisterPlayer(toy::kit::runtime::CharacterRegistry& registry, MagicObserver* hud = nullptr);

} // namespace onitaiji
