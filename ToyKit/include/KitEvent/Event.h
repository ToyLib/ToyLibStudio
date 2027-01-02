#pragma once
#include "KitEvent/EventScope.h"
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <variant>

namespace toy::kit {

// 発信元が破棄されても参照できるよう、発信時の情報を値で保持する。
struct EventSource
{
    std::string definitionId;
    std::uint64_t instanceId{};
    std::string state;
    std::string placementId;
};

using EventValue = std::variant<bool, std::int64_t, double, std::string>;
using EventPayload = std::map<std::string, EventValue>;

struct ScenarioTrace;

struct Event
{
    std::string name;
    EventScope scope{EventScope::Scene};
    EventSource source;
    std::uint64_t targetId{};
    EventPayload payload;
    // 配送条件やペイロードとは独立した、台本上の発行位置。
    std::shared_ptr<const ScenarioTrace> scenario{};
};

} // namespace toy::kit
