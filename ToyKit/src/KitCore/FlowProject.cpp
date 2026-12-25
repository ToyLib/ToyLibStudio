#include "KitCore/FlowProject.h"
#include "KitEvent/EventDocument.h"
#include "KitScene/SceneLayoutDocument.h"
#include "KitStudio/GearPaths.h"
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;

void FlowProject::Validate(const EventRegistry& events) const
{
    flow.Validate();
    ValidateEventReferences(events,flow);
    for (const auto& [id,node] : flow.scenes)
        if (!scenes.contains(id)) throw std::invalid_argument("Unknown scene: " + id);

    for (const auto& [id,scene] : scenes)
    {
        if (!scene.phases) continue;
        try
        {
            const auto& ids = scene.placements;
            if (ids.missingIDs) throw std::invalid_argument("Missing placement IDs");
            scene.phases->ValidateDependencies(events,ids.spawners,ids.npcs,[&](const std::string& key) {
                auto it = scenarios.find(key);
                if (it == scenarios.end()) throw std::invalid_argument("Unknown scenario: " + key);
                return it->second;
            });
        }
        catch (const std::exception& e)
        {
            throw std::invalid_argument("Scene " + id + ": " + e.what());
        }
    }
    for (const auto& [id,scenario] : scenarios)
    {
        if (scenario.eventID != id) throw std::invalid_argument("Mismatched scenario ID: " + id);
        try
        {
            scenario.Validate();
            ValidateEventReferences(events,scenario);
        }
        catch (const std::exception& e)
        {
            throw std::invalid_argument("Scenario " + id + ": " + e.what());
        }
    }
}

ScenePlacements ReadScenePlacements(const fs::path& scene)
{
    ScenePlacements ids;
    const auto file = scene / "Layout.json";
    if (!fs::exists(file)) return ids;
    const auto layout = LoadSceneLayout(file.string());
    if (!layout) throw std::invalid_argument("Invalid layout: " + file.string());
    for (const auto& npc : layout->desc.npcs)
    {
        if (npc.targetId.empty()) ids.missingIDs = true;
        else ids.npcs.push_back(npc.targetId);
    }
    for (const auto& spawner : layout->desc.spawners)
    {
        if (spawner.id.empty()) ids.missingIDs = true;
        else ids.spawners.push_back(spawner.id);
    }
    return ids;
}

FlowProject ReadFlowProject(const fs::path& game)
{
    const GearPaths paths(game);
    FlowProject result;
    result.flow = ReadFlow(game / "KitGear/GameFlow.json");
    for (const auto& entry : ScanScenarios(paths.Directory(GearPaths::Scenarios)))
    {
        if (!entry.error.empty()) throw std::invalid_argument(entry.file.string() + ": " + entry.error);
        auto data = LoadScenario(entry.file);
        if (data.eventID != entry.id || !result.scenarios.emplace(entry.id,std::move(data)).second)
            throw std::invalid_argument("Duplicate or changed scenario: " + entry.id);
    }
    const auto root = paths.Directory(GearPaths::Scenes);
    if (fs::exists(root))
        for (const auto& entry : fs::directory_iterator(root))
        {
            const auto id = entry.path().filename().string();
            if (!GearPaths::ValidId(id) || entry.is_symlink() || !entry.is_directory()) continue;
            auto& scene = result.scenes[id];
            const auto file = entry.path() / "Phases.json";
            if (fs::exists(file))
            {
                scene.phases = ReadPhases(file);
                scene.placements = ReadScenePlacements(entry.path());
            }
        }
    return result;
}
}
