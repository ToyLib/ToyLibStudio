#pragma once

#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

toy::kit::character::EnemyFactory MakeDinoFactory(const toy::AssetManager& assets);
toy::kit::character::EnemyFactory MakeOrcFactory(const toy::AssetManager& assets);

} // namespace onitaiji
