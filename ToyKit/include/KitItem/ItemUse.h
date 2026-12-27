#pragma once
#include "KitItem/Inventory.h"

namespace toy::kit {
class Character;
enum class ItemUseResult { Success, NotOwned, NotUsable, InvalidTarget, NoEffect };

namespace item_use {
ItemUseResult CanUse(const Inventory& bag, const std::string& id, const Character& target);
ItemUseResult Use(Inventory& bag, const std::string& id, Character& target);
}
} // namespace toy::kit
