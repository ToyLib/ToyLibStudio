#pragma once
#include "KitGameplay/GameplayEffect.h"
#include <string>
#include <optional>
#include <vector>

namespace toy::kit {
struct ItemUseDesc
{
    bool consume = true;
    std::vector<GameplayEffectDesc> effects;
    bool operator==(const ItemUseDesc&) const = default;
};

struct ItemDesc
{
    std::string id, name, description, icon, category;
    int maxStack = 99;
    int sortOrder = 0;
    std::optional<ItemUseDesc> use;
    bool operator==(const ItemDesc&) const = default;
    void Validate() const;
};
} // namespace toy::kit
