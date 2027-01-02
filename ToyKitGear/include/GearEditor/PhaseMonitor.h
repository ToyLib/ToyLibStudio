#pragma once

#include "KitScenario/Phase/PhaseHistory.h"

namespace toy::kit
{
class GameFlow;

namespace gear
{
class PhaseMonitor
{
public:
    void Draw(PhaseHistory& history, const EventRegistry& registry, GameFlow* flow = nullptr);

private:
    std::string mSearch;
    std::optional<PhaseRecord> mPinned;
    bool mRelevantOnly{};
};
}
}
