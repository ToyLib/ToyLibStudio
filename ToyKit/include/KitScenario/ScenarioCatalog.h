#pragma once

#include "KitScenario/ScenarioDesc.h"
#include <map>

namespace toy::kit {

// 解決済みの台本を eventID で登録・検索する。
class ScenarioCatalog
{
public:
    void Register(ScenarioDesc scenario);
    bool Contains(const std::string& id) const { return mEntries.contains(id); }
    const ScenarioDesc& Get(const std::string& eventID) const;

private:
    std::map<std::string, ScenarioDesc> mEntries;
};

} // namespace toy::kit
