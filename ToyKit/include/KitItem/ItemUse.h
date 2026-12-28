#pragma once
#include "KitItem/Inventory.h"

namespace toy::kit {
class Character;
enum class ItemUseResult { Success, NotOwned, NotUsable, InvalidTarget, NoEffect };

struct ItemUseReport { ItemUseResult result; int healed = 0; };

namespace item_use {
// 所持数と対象への効果を確認する。所持品と対象の状態は変えない。
ItemUseResult CanUse(const Inventory& bag, const std::string& id, const Character& target);
// 確定時に再判定し、消耗品なら効果の適用前に所持数を 1 減らす。
ItemUseReport Use(Inventory& bag, const std::string& id, Character& target);
}
} // namespace toy::kit
