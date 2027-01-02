#pragma once

#include "KitScenario/Phase/PhaseController.h"
#include <chrono>
#include <deque>
#include <source_location>

namespace toy::kit
{
struct PhaseRouteState
{
    PhaseTransition route;
    int hits{};
    bool conditionsMet{};
    std::vector<std::optional<int>> actual;
};

struct PhaseSnapshot
{
    std::string phase;
    std::map<std::string, int> values;
    std::map<std::string, ObjectiveProgress> objectives;
    std::vector<PhaseRouteState> routes;
};

// 遷移によって破棄される直前の目標・カウント・条件値を保持する。
struct PhaseDecision
{
    enum class Status { Evaluated, NoPhase, PreviousPhase, Disabled, ChangingScene, OutsideScope };
    Status status{Status::Evaluated};
    PhaseSnapshot state;
    std::map<std::string, int> before;
    std::optional<size_t> selected;
};

struct PhaseRecord
{
    std::uint64_t number{};
    std::string scene;
    Event event;
    PhaseDecision decision;
    double seconds{};
    std::source_location location{};
};

class PhaseHistory
{
public:
    static constexpr size_t kCapacity{200};
    PhaseRecord& Append(const std::string& scene, const Event& event, std::source_location location = {})
    {
        if (mRecords.size() == kCapacity)
        {
            mRecords.pop_front();
        }
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - mStart;
        return mRecords.emplace_back(PhaseRecord{++mNumber, scene, event, {}, elapsed.count(), location});
    }
    const auto& Records() const { return mRecords; }
    void Clear() { mRecords.clear(); }

private:
    std::chrono::steady_clock::time_point mStart{std::chrono::steady_clock::now()};
    std::uint64_t mNumber{};
    std::deque<PhaseRecord> mRecords;
};
}
