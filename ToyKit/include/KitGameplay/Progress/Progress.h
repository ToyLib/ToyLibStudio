#pragma once

#include <set>
#include <string>

namespace toy::kit
{
struct Progress
{
    std::string scene;
    std::string milestone;
    std::set<std::string> flags;
    bool Has(const std::string& id) const { return flags.contains(id); }
    void Set(const std::string& id, bool value = true)
    {
        if (value)
        {
            flags.insert(id);
        }
        else
        {
            flags.erase(id);
        }
    }
    bool operator==(const Progress&) const = default;
};
}
