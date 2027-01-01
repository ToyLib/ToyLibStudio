#pragma once

#include "KitGameplay/Progress/Progress.h"
#include "KitGameplay/Item/Inventory.h"
#include <filesystem>

namespace toy::kit
{
struct SaveData
{
    Progress progress;
    std::vector<ItemStack> items;
    bool operator==(const SaveData&) const = default;
};

std::filesystem::path SaveDirectory(const std::string& game);
void WriteSave(const std::filesystem::path& file, const SaveData& data);
SaveData ReadSave(const std::filesystem::path& file);
bool RestoreItems(const SaveData& data, Inventory& bag);
}
