#pragma once
#include "GearUI/LuaSource.h"
#include <functional>

namespace toy::kit::gear {
struct LuaCompletion
{
    size_t begin, end;
    std::string insert;
    size_t caret;
    std::string signature, description;
};
using LuaCandidates = std::vector<LuaCompletion>;

struct LuaLanguage
{
    std::function<std::string(std::string_view, size_t, std::string_view)> help;
    std::function<void(std::string_view, const LuaSource&)> changed;
    // Optional version for external data. Only queried while suggestions are visible.
    std::function<size_t()> revision;
    std::function<LuaCandidates(std::string_view, size_t, const LuaSource&)> complete;
};

inline size_t LuaWordStart(std::string_view text, size_t p)
{
    while (p && (text[p-1] == '_' || (text[p-1] >= 'a' && text[p-1] <= 'z') ||
           (text[p-1] >= 'A' && text[p-1] <= 'Z') || (text[p-1] >= '0' && text[p-1] <= '9')))
    {
        --p;
    }
    return p;
}

inline void SuggestCall(LuaCandidates& list, std::string_view text, size_t start, size_t pos,
                        std::string_view name, std::string_view signature, std::string_view help)
{
    if (!name.starts_with(text.substr(start,pos-start)))
    {
        return;
    }
    auto end = text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_0123456789",pos);
    end = std::min(end,text.size());
    auto next = text.find_first_not_of(" \t",end);
    bool exists = next != text.npos && text[next] == '(';
    if (exists && name == text.substr(start,end-start))
    {
        return;
    }
    auto value = std::string(name) + (exists ? "" : "()");
    list.push_back({start,end,value,name.size()+(exists ? next-end+1 : 1),
                    std::string(signature),std::string(help)});
}
}
