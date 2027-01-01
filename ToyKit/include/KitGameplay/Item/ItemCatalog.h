#pragma once
#include "KitGameplay/Item/ItemDesc.h"
#include <map>
#include <vector>

namespace toy::kit {
class ItemCatalog
{
public:
    explicit ItemCatalog(std::vector<ItemDesc> definitions);
    const ItemDesc* Find(const std::string& id) const;
private:
    std::map<std::string, ItemDesc> items;
};
} // namespace toy::kit
