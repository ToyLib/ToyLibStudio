#pragma once
#include "KitStudio/Asset/AssetCatalog.h"
#include "KitCore/Project/DefinitionPaths.h"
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
    unsigned temporary{};
    auto operator<=>(const Key&) const = default;
};

using toy::kit::assets::folders;
using toy::kit::assets::Folder;

template<class T> struct History
{
    std::vector<T> states;
    size_t cursor{};
    void Reset(const T& initial)
    {
        states.assign(1, initial);
        cursor = 0;
    }
    void Record(const T& value)
    {
        if (!states.empty() && states[cursor] == value)
        {
            return;
        }
        if (!states.empty())
        {
            states.erase(states.begin()+cursor+1, states.end());
        }
        if (states.size() == 64)
        {
            states.erase(states.begin());
        }
        states.push_back(value);
        cursor = states.size()-1;
    }
    const T* Step(int delta)
    {
        if (states.empty() || (delta < 0 ? cursor == 0 : cursor+1 == states.size()))
        {
            return nullptr;
        }
        cursor = delta < 0 ? cursor-1 : cursor+1;
        return &states[cursor];
    }
};
}
