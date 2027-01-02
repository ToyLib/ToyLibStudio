#pragma once

#include "KitEvent/EventDesc.h"
#include <array>
#include <optional>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {

struct ScenarioRoute
{
    bool operator==(const ScenarioRoute&) const = default;
    std::string next;
    std::optional<EventEmissionDesc> emission;
};

struct ScenarioCamera
{
    bool operator==(const ScenarioCamera&) const = default;
    std::string position; // MarkerDesc ID
    std::string actor;    // シーンが割り当てる演者 ID
    std::string marker;   // CharacterMarker ID（省略時は演者の原点）
    std::array<float, 3> offset{};
    float duration{};
};

struct ScenarioLine
{
    bool operator==(const ScenarioLine&) const = default;
    std::string speaker;
    std::string text;
    std::vector<std::string> choices;
    // 通常行は 1 件、選択肢付きなら表示順に 1 件ずつ。
    std::vector<ScenarioRoute> routes;

    std::optional<ScenarioCamera> camera;
    std::optional<std::string> environment; // 未指定なら前の環境を維持
    int defaultChoice{};
    float environmentDuration{}; // プリセット切替時の天候と局所光の補間秒数
    std::string Message() const;
};

struct ScenarioDesc
{
    std::string eventID;
    std::string start;
    std::map<std::string, ScenarioLine> lines;
    void Validate() const;
};

} // namespace toy::kit
