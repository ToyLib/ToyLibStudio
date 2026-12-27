#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitCore/FlowDefinition.h"
#include "KitEvent/EventDocument.h"
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioDocument.h"

namespace toy::kit {
struct ScenePlacements
{
    std::vector<std::string> npcs, spawners;
    bool missingIDs = false;
    std::map<std::string, InteractionSpec> interactions;
    // 未完成の下書きも扱えるよう、参照先の検証と一覧の生成を分ける。
    std::vector<PhaseScenario> Scenarios(const PhaseDefinition& phase) const;
};

struct ScenarioTransition
{
    std::string scene, phase;
    EventReference signal, transition;
    std::string Warning(const EventRegistry& events) const;
};

struct FlowScene
{
    ScenePlacements placements;
    std::optional<PhaseDesc> phases;
};

// ファイルを使わずに構築可能。シーンと台本はフローから未参照のものも含める。
struct FlowProject
{
    FlowDefinition flow;
    std::map<std::string, FlowScene> scenes;
    std::map<std::string, ScenarioDesc> scenarios;
    void Validate(const EventRegistry& events) const;
    std::vector<ScenarioTransition> ScenarioTransitions() const;
};

std::vector<std::string> ListFlowScenes(const DefinitionPaths& paths);
ScenePlacements ReadScenePlacements(const DefinitionPaths& paths, const std::filesystem::path& scene);
FlowProject ReadFlowProject(const DefinitionPaths& paths);

struct ScenarioFile
{
    std::filesystem::path file;
    ScenarioDocument data, baseline;
    std::optional<std::string> source;

    void New(const DefinitionPaths& paths, const std::filesystem::path& root, const std::string& eventID);
    void Open(const DefinitionPaths& paths, const std::filesystem::path& path);
    void Save(const DefinitionPaths& paths, const EventRegistry& events);
    bool Dirty() const { return data != baseline; }
};

struct PhaseFile
{
    std::filesystem::path file;
    PhaseDesc data, baseline;
    std::optional<std::string> source;
    ScenePlacements placements;
    std::vector<std::string> UnknownTargets(const PhaseDefinition& phase, bool enemy) const;
    void Open(const DefinitionPaths& paths, const std::filesystem::path& scene);
    void Save(const DefinitionPaths& paths, const EventRegistry& events);
    bool Dirty() const { return data != baseline; }
};

}
