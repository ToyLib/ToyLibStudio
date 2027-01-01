#include "KitGameplay/Item/Inventory.h"
#include <algorithm>

namespace toy::kit {
int Inventory::Count(const std::string& id) const
{
    const auto it = counts.find(id);
    return it == counts.end() ? 0 : it->second;
}

bool Inventory::Has(const std::string& id, int count) const
{
    return count > 0 && Count(id) >= count;
}

bool Inventory::CanAdd(const std::string& id, int count) const
{
    const auto* item = Catalog().Find(id);
    return item && count > 0 && count <= item->maxStack - Count(id);
}

bool Inventory::Add(const std::string& id, int count)
{
    if (!CanAdd(id, count))
    {
        return false;
    }
    counts[id] += count;
    return true;
}

bool Inventory::Remove(const std::string& id, int count)
{
    if (!Has(id, count))
    {
        return false;
    }
    if ((counts.at(id) -= count) == 0)
    {
        counts.erase(id);
    }
    return true;
}

std::vector<ItemStack> Inventory::Items() const
{
    std::vector<ItemStack> result;
    for (const auto& [id, count] : counts)
    {
        result.push_back({id, count});
    }
    // 同じ表示順の項目は map の ID 順を維持する。
    std::stable_sort(result.begin(), result.end(), [this](const auto& a, const auto& b) {
        return Catalog().Find(a.itemId)->sortOrder < Catalog().Find(b.itemId)->sortOrder;
    });
    return result;
}
} // namespace toy::kit
