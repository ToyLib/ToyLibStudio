#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitItem/ItemCatalog.h"

namespace toy::kit {
ItemDesc ParseItem(const std::string& source);
std::string ItemJson(const ItemDesc& item);
ItemDesc ReadItem(const DefinitionPaths& paths, const std::string& id);
std::vector<std::string> ItemIds(const DefinitionPaths& paths);
ItemCatalog LoadItemCatalog(const DefinitionPaths& paths);
} // namespace toy::kit
