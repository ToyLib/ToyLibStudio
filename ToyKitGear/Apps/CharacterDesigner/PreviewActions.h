#pragma once
#include "Project.h"
#include "GearUI/Text.h"
#include <deque>

namespace character_designer {
struct SimulatedAction final : rt::ActionInstance
{
    float remaining;
    bool estimated;
    rt::ActionStatus decision = rt::ActionStatus::Running;
    explicit SimulatedAction(float seconds) : remaining(seconds), estimated(seconds > 0) {}
    rt::ActionStatus Update(toy::kit::Character&, float dt) override
    {
        if (decision != rt::ActionStatus::Running) return decision;
        if (estimated && (remaining -= dt) <= 0) return rt::ActionStatus::Completed;
        return rt::ActionStatus::Running;
    }
};

// Only bind the private preview copy. Services, predicates and the game's registry stay intact.
inline void BindPreviewActions(rt::CharacterRegistry& registry)
{
    for (const auto& id : registry.catalogActions)
    {
        auto& spec = registry.actions.at(id);
        if (spec.Executable() || !spec.service.empty()) continue;
        if (spec.catalogOngoing)
            spec.create = [duration = spec.policy.duration] { return std::make_unique<SimulatedAction>(duration); };
        else
            spec.handler = [](auto&, const auto&) { return true; };
    }
}

inline std::string PreviewBlock(rt::CharacterRegistry registry, const rt::StateGraph& graph)
{
    BindPreviewActions(registry);
    return registry.UnlinkedDependency(graph);
}

struct PreviewLog
{
    enum class Kind { Started, Simulated, Error };
    struct Entry
    {
        float time;
        std::string message;
        Kind kind;
        unsigned count = 1;
    };
    std::deque<Entry> rows;
    float time = 0, until = 0;
    std::string bubble;
    void Record(const std::string& message, Kind kind, const std::string& id = {})
    {
        if (!rows.empty() && rows.back().message == message && rows.back().kind == kind &&
            time - rows.back().time < .5f)
        {
            ++rows.back().count;
            rows.back().time = time;
        }
        else
        {
            if (rows.size() >= 64) rows.pop_front();
            rows.push_back({time, message, kind});
        }
        if (kind == Kind::Simulated && !id.empty())
        {
            bubble = id.substr(id.rfind('.') + 1);
            if (rows.back().count > 1) bubble += " x" + std::to_string(rows.back().count);
            until = time + 1.6f;
        }
    }
};
}
