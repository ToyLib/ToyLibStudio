#pragma once
#include "KitStudio/AssetOperations.h"
#include "Common/Project.h"

namespace studio::assets {
using Path = fs::path;
enum class Kind { Folder, Image, Model, Audio, Definition, Other };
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
    bool hasAssets = false;
    std::vector<Item> entries;
    explicit Library(const Project& selected);
    void Refresh();
    Path Logical(const Path& file) const;
    std::string Designer(const Path& file) const;
};
std::string Lower(std::string text);
}
