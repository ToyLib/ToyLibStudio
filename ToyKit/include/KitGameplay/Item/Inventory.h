#pragma once
#include <memory>
#include <stdexcept>
#include "KitGameplay/Item/ItemCatalog.h"

namespace toy::kit {
struct ItemStack
{
    std::string itemId;
    int count{};
    bool operator==(const ItemStack&) const = default;
};

class Inventory
{
public:
    explicit Inventory(std::shared_ptr<const ItemCatalog> definitions) : catalog(std::move(definitions))
    {
        if (!catalog)
        {
            throw std::invalid_argument("Missing item catalog");
        }
    }
    explicit Inventory(ItemCatalog definitions) : Inventory(std::make_shared<const ItemCatalog>(std::move(definitions))) {}
    const ItemCatalog& Catalog() const { return *catalog; }
    int Count(const std::string& id) const;
    bool Has(const std::string& id, int count = 1) const;
    bool CanAdd(const std::string& id, int count = 1) const;
    bool Add(const std::string& id, int count = 1);
    bool Remove(const std::string& id, int count = 1);
    std::vector<ItemStack> Items() const;
    void Clear() { counts.clear(); }
private:
    std::shared_ptr<const ItemCatalog> catalog;
    std::map<std::string, int> counts;
};
} // namespace toy::kit
