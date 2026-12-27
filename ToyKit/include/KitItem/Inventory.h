#pragma once
#include "KitItem/ItemCatalog.h"

namespace toy::kit {
struct ItemStack
{
    std::string itemId;
    int count = 0;
    bool operator==(const ItemStack&) const = default;
};

class Inventory
{
public:
    explicit Inventory(ItemCatalog catalog) : catalog(std::move(catalog)) {}
    const ItemCatalog& Catalog() const { return catalog; }
    int Count(const std::string& id) const;
    bool Has(const std::string& id, int count = 1) const;
    bool CanAdd(const std::string& id, int count = 1) const;
    bool Add(const std::string& id, int count = 1);
    bool Remove(const std::string& id, int count = 1);
    std::vector<ItemStack> Items() const;
    void Clear() { counts.clear(); }
private:
    ItemCatalog catalog;
    std::map<std::string, int> counts;
};
} // namespace toy::kit
