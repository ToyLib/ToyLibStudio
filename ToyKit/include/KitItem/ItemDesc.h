#pragma once
#include <string>
#include <optional>
#include <vector>

namespace toy::kit {
enum class ItemEffectType { HealHP };

struct ItemEffectDesc
{
    ItemEffectType type = ItemEffectType::HealHP;
    int amount = 1;
    bool operator==(const ItemEffectDesc&) const = default;
};

struct ItemUseDesc
{
    bool consume = true;
    std::vector<ItemEffectDesc> effects;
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
