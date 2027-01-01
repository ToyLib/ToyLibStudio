#include "KitGameplay/Item/ItemUse.h"
#include <utility>

namespace toy::kit::item_use {
ItemUseResult CanUse(const Inventory& bag, const std::string& id, const Character& target)
{
    if (!bag.Has(id))
    {
        return ItemUseResult::NotOwned;
    }
    const auto& use = bag.Catalog().Find(id)->use;
    if (!use)
    {
        return ItemUseResult::NotUsable;
    }
    switch (effect::CanApply(use->effects, target))
    {
    case effect::Result::Success: return ItemUseResult::Success;
    case effect::Result::InvalidTarget: return ItemUseResult::InvalidTarget;
    case effect::Result::NoEffect: return ItemUseResult::NoEffect;
    default: return ItemUseResult::NotUsable;
    }
}

ItemUseReport Use(Inventory& bag, const std::string& id, Character& target)
{
    const auto result = CanUse(bag, id, target);
    if (result != ItemUseResult::Success)
    {
        return {result};
    }
    const auto& use = *bag.Catalog().Find(id)->use;
    if (use.consume && !bag.Remove(id))
    {
        return {ItemUseResult::NotOwned};
    }
    auto report = effect::Apply(use.effects, target);
    return {ItemUseResult::Success, std::move(report.effects)};
}
} // namespace toy::kit::item_use
