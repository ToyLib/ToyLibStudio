#include "KitItem/ItemUse.h"
#include "KitCharacter/Health.h"

namespace toy::kit::item_use {
ItemUseResult CanUse(const Inventory& bag, const std::string& id, const Character& target)
{
    if (!bag.Has(id)) return ItemUseResult::NotOwned;
    const auto& use = bag.Catalog().Find(id)->use;
    if (!use) return ItemUseResult::NotUsable;
    const auto status = target.GetStatus();
    if (!status || status->defeated) return ItemUseResult::InvalidTarget;
    // ItemCatalog validates every effect. All supported effects restore HP.
    return status->hp < status->maxHp ? ItemUseResult::Success : ItemUseResult::NoEffect;
}

ItemUseResult Use(Inventory& bag, const std::string& id, Character& target)
{
    const auto result = CanUse(bag, id, target);
    if (result != ItemUseResult::Success) return result;
    const auto& use = *bag.Catalog().Find(id)->use;
    if (use.consume && !bag.Remove(id)) return ItemUseResult::NotOwned;
    for (const auto& effect : use.effects)
        health::Heal(target, effect.amount);
    return ItemUseResult::Success;
}
} // namespace toy::kit::item_use
