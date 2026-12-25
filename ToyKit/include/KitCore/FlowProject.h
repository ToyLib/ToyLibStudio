#pragma once
#include "KitCore/FlowDefinition.h"
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"

namespace toy::kit {
struct ScenePlacements
{
    std::vector<std::string> npcs, spawners;
    bool missingIDs = false;
};

struct FlowScene
{
    ScenePlacements placements;
    std::optional<PhaseDocument> phases;
};

// ファイルを使わずに構築可能。シーンと台本はフローから未参照のものも含める。
struct FlowProject
{
    FlowDefinition flow;
    std::map<std::string, FlowScene> scenes;
    std::map<std::string, ScenarioDesc> scenarios;
    void Validate(const EventRegistry& events) const;
};

ScenePlacements ReadScenePlacements(const std::filesystem::path& scene);
FlowProject ReadFlowProject(const std::filesystem::path& game);
}
