#pragma once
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

struct Library
{
    Project project;
    Path root, assets, kit, engine;
    bool hasAssets = false;
    std::vector<Item> entries;
    explicit Library(const Project& selected);
    void Refresh();
    Path Logical(const Path& file) const;
    std::string Designer(const Path& file) const;
    bool Writable(const Path& file) const;
    Path Create(const Path& dir, const std::string& name, const Path& source = {}) const;
    Path Rename(const Path& file, const std::string& name) const;
    void Remove(const Path& file) const;
private:
    Path Destination(const Path& dir, const std::string& name) const;
};
std::string Lower(std::string text);
}
