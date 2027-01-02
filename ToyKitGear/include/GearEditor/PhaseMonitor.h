#pragma once

#include <utility>
#include "KitScenario/Phase/PhaseHistory.h"

namespace toy::kit
{
class GameFlow;

namespace gear
{
struct PhaseJump
{
    enum class Target { Event, Progress, Transition, Scenario, ScenarioRoute };
    Target target{};
    std::string name;
    std::string scene{};
    int index{-1};
    PhaseTransition route{};
    std::shared_ptr<const ScenarioTrace> scenario{};
};

class PhaseMonitor
{
public:
    void Draw(PhaseHistory& history, const EventRegistry& registry, GameFlow* flow = nullptr);

    std::optional<PhaseJump> TakeJump() { return std::exchange(mJump, std::nullopt); }
    void ReportError(std::string message) { mError = std::move(message); }

private:
    std::optional<PhaseJump> mJump, mConfirm;
    std::string mError;
    std::string mSearch;
    std::optional<PhaseRecord> mPinned;
    bool mRelevantOnly{};
};
}
}
