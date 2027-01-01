#pragma once
#include "KitStudio/Asset/AssetCatalog.h"
#include "KitStudio/Asset/AssetOperations.h"
#include "Common/Project.h"

namespace studio::assets {
using Path = fs::path;
using toy::kit::assets::Kind;
inline constexpr const char* Labels[] = {"Folder","Image","Model","Audio","JSON","Other"};
struct Item
{
    Path file;
    Kind kind;
    std::string name;
    std::string search;
};

struct Library : toy::kit::AssetOperations
{
    Project project;
    Path assets, kit, engine;
    bool hasAssets{};
    std::vector<Item> entries;
    explicit Library(const Project& selected);
    void Refresh();
    Path Logical(const Path& file) const;
    std::string Designer(const Path& file) const;
};
std::string Lower(std::string text);
}
