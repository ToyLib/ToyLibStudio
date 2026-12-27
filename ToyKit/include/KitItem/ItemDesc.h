#pragma once
#include <string>

namespace toy::kit {
struct ItemDesc
{
    std::string id, name, description, icon, category;
    int maxStack = 99;
    int sortOrder = 0;
    bool operator==(const ItemDesc&) const = default;
    void Validate() const;
};
} // namespace toy::kit
