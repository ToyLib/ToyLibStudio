#include "KitScenario/ScenarioCatalog.h"
#include <stdexcept>

namespace toy::kit {

void ScenarioCatalog::Register(ScenarioDesc scenario)
{
    scenario.Validate();
    const auto id = scenario.eventID;
    if (!mEntries.emplace(id, std::move(scenario)).second)
    {
        throw std::invalid_argument("Duplicate scenario eventID: " + id);
    }
}

const ScenarioDesc& ScenarioCatalog::Get(const std::string& eventID) const
{
    auto it = mEntries.find(eventID);
    if (it == mEntries.end())
    {
        throw std::runtime_error("Unavailable scenario eventID: " + eventID);
    }
    return it->second;
}

} // namespace toy::kit
