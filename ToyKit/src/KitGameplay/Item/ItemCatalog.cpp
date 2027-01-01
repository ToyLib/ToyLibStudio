#include "KitGameplay/Item/ItemCatalog.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <stdexcept>
namespace toy::kit {
ItemCatalog::ItemCatalog(std::vector<ItemDesc> definitions)
{
    for (auto& item : definitions)
    {
        item.Validate();
        const auto id = item.id;
        if (!items.try_emplace(id, std::move(item)).second)
        {
            throw std::invalid_argument("Duplicate item ID: " + id);
        }
    }
}

const ItemDesc* ItemCatalog::Find(const std::string& id) const
{
    const auto it = items.find(id);
    return it == items.end() ? nullptr : &it->second;
}

}
