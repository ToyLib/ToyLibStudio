#pragma once
#include "KitCore/DefinitionPaths.h"
#include "Common/Project.h"
#include <optional>

namespace studio::assets {
// Empty inspectors do not require confirmation. A populated untitled asset does.
constexpr bool NeedsSave(bool saved, bool populated, bool modified)
{
    return modified || (!saved && populated);
}

struct Key
{
    fs::path game;
    std::string folder;
    fs::path logical;
    unsigned temporary = 0;
    auto operator<=>(const Key&) const = default;
};

inline constexpr const char* folders[]{"Items", "Objects", "Particles", "Projectiles", "Characters", "Terrain"};

inline std::string Folder(const fs::path& path)
{
    if (path != path.lexically_normal() || path.is_absolute()) return {};
    for (auto name : folders)
    {
        const auto relative = path.lexically_relative(toy::kit::DefinitionPaths::Folder(name));
        if (relative.empty() || *relative.begin() == ".." || relative.extension() != ".json") continue;
        const std::string_view kind(name);
        if ((kind == "Items" || kind == "Characters" || kind == "Projectiles") && relative.has_parent_path()) continue;
        if (kind == "Terrain" && toy::kit::DefinitionPaths::TerrainId(relative).empty()) continue;
        return name;
    }
    return {};
}

template<class T> struct History
{
    std::vector<T> states;
    size_t cursor = 0;
    void Reset(const T& initial)
    {
        states.assign(1, initial);
        cursor = 0;
    }
    void Record(const T& value)
    {
        if (!states.empty() && states[cursor] == value) return;
        if (!states.empty()) states.erase(states.begin()+cursor+1, states.end());
        if (states.size() == 64) states.erase(states.begin());
        states.push_back(value);
        cursor = states.size()-1;
    }
    const T* Step(int delta)
    {
        if (states.empty() || (delta < 0 ? cursor == 0 : cursor+1 == states.size())) return nullptr;
        cursor = delta < 0 ? cursor-1 : cursor+1;
        return &states[cursor];
    }
};
}
