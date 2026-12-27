#pragma once
#include "KitItem/Inventory.h"

namespace toy::kit {
class Character;
enum class ItemUseResult { Success, NotOwned, NotUsable, InvalidTarget, NoEffect };

struct ItemUseReport { ItemUseResult result; int healed = 0; };

namespace item_use {
ItemUseResult CanUse(const Inventory& bag, const std::string& id, const Character& target);
ItemUseReport Use(Inventory& bag, const std::string& id, Character& target);
}
} // namespace toy::kit
