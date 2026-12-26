#include "KitCore/FlowJson.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitScenario/ScenarioJson.h"
#include "KitPhase/PhaseJson.h"
#include "../KitStudio/JsonDocument.h"
#include <fstream>
#include <algorithm>
#include "KitCore/FlowProject.h"
#include <set>
#include "KitScene/SceneLayoutDocument.h"
#include "KitCore/DefinitionPaths.h"
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;

std::string ScenarioTransition::Warning(const EventRegistry& events) const
{
    const auto* desc = events.Find(signal.name);
    if (!desc) return {};
    const auto scope = signal.scope.value_or(desc->defaultScope);
    if (!ScopeMismatch(transition.use,scope)) return {};
    return scene + "/" + phase + " / " + signal.location.scenarioID + "/" + signal.location.ownerID
        + " #" + std::to_string(signal.location.routeIndex+1) + " / " + signal.name + " (" + ToString(scope)
        + ") cannot reach " + (transition.use == EventUse::SceneTransition ? "scene " : "phase ")
        + transition.location.ownerID + " -> " + transition.location.targetID;
}

// 台本が実際に紐づくシーン・フェーズの遷移だけを照合する。別の発行元は妨げない。
std::vector<ScenarioTransition> FlowProject::ScenarioTransitions() const
{
    std::vector<ScenarioTransition> result;
    const auto sceneRoutes = CollectEventReferences(flow);
    for (const auto& [sceneID,scene] : scenes)
    {
        if (!scene.phases) continue;
        const auto phaseRoutes = CollectEventReferences(*scene.phases);
        for (const auto& [phaseID,phase] : scene.phases->phases)
        {
            std::set<std::string> seen;
            for (const auto& talk : phase.events)
            {
                auto it = scenarios.find(talk.scenario);
                if (it == scenarios.end() || !seen.insert(talk.scenario).second) continue;
                for (const auto& signal : CollectEventReferences(it->second))
                {
                    auto match = [&](const auto& routes, const auto& owner) {
                        for (const auto& route : routes)
                            if (route.location.ownerID == owner && route.name == signal.name &&
                                EventFilter{route.name,route.fields,route.count}.Matches(
                                    Event{.name=signal.name,.payload=signal.fields}))
                                result.push_back({sceneID,phaseID,signal,route});
                    };
                    match(sceneRoutes,sceneID);
                    match(phaseRoutes,phaseID);
                }
            }
        }
    }
    return result;
}

void FlowProject::Validate(const EventRegistry& events) const
{
    flow.Validate(&events);
    for (const auto& [id,node] : flow.scenes)
        if (!scenes.contains(id)) throw std::invalid_argument("Unknown scene: " + id);

    for (const auto& [id,scene] : scenes)
    {
        if (!scene.phases) continue;
        try
        {
            const auto& ids = scene.placements;
            if (ids.missingIDs) throw std::invalid_argument("Missing placement IDs");
            scene.phases->Validate();
            ValidateEventReferences(events,*scene.phases);
            scene.phases->ValidateReferences(ids.spawners,ids.npcs,[&](const std::string& key) {
                return scenarios.contains(key);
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
    const auto file = DefinitionPaths::SceneFileIn(scene, DefinitionPaths::SceneFile::Layout);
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

FlowProject ReadFlowProject(const DefinitionPaths& paths)
{
    FlowProject result;
    result.flow = ReadFlow(paths.Resolve(DefinitionPaths::Flow()));
    auto catalog = SceneDefinitionResolver::ReadScenarios(paths.Directory(DefinitionPaths::Scenarios));
    for (const auto& entry : catalog.files)
        if (!entry.error.empty()) throw std::invalid_argument(entry.file.string() + ": " + entry.error);
    result.scenarios = std::move(catalog.definitions);
    for (const auto& id : ListFlowScenes(paths))
    {
        auto& scene = result.scenes[id];
        const auto dir = paths.Resolve(DefinitionPaths::Scene(id));
        const auto file = DefinitionPaths::SceneFileIn(dir, DefinitionPaths::SceneFile::Phases);
        if (fs::exists(file))
        {
            scene.phases = ReadPhases(file);
            scene.placements = ReadScenePlacements(dir);
        }
    }
    return result;
}

std::vector<std::string> ListFlowScenes(const DefinitionPaths& paths)
{
    const auto root = paths.Directory(DefinitionPaths::Scenes);
    std::vector<std::string> ids;
    if (!fs::exists(root)) return ids;
    for (const auto& entry : fs::directory_iterator(root))
    {
        const auto name = entry.path().filename().generic_u8string();
        std::string id(name.begin(),name.end());
        if (DefinitionPaths::ValidId(id) && !entry.is_symlink() && entry.is_directory())
            ids.push_back(std::move(id));
    }
    std::ranges::sort(ids);
    return ids;
}

namespace {
std::string Read(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open file: " + file.string());
    }
    return std::string(std::istreambuf_iterator<char>(input), {});
}

void CheckNew(const fs::path& root, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::runtime_error("Start with a letter. Use A-Z, a-z, 0-9 and single underscores.");
    }
    if (fs::exists(root / DefinitionPaths::JsonFile(id)))
    {
        throw std::runtime_error("A file with that name already exists.");
    }
    for (const auto& entry : SceneDefinitionResolver::ReadScenarios(root).files)
    {
        if (entry.id == id)
        {
            throw std::runtime_error("This scenario ID is already in use.");
        }
    }
}
} // namespace

void ScenarioFile::New(const fs::path& root, const std::string& eventID)
{
    CheckNew(root, eventID);
    file = root / DefinitionPaths::JsonFile(eventID);
    baseline = {};
    source.reset();
    data = {};
    data.eventID = eventID;
    data.start = "start";
    auto& node = data.nodes.emplace_back();
    node.id = data.start;
    node.routes.emplace_back();
}

void ScenarioFile::Open(const fs::path& path)
{
    auto json = Read(path);
    auto parsed = ParseScenarioDocument(json);
    file = path;
    source = std::move(json);
    data = baseline = std::move(parsed);
}

void ScenarioFile::Save(const DefinitionPaths& paths, const EventRegistry& events)
{
    paths.RequireJsonDestination(DefinitionPaths::Scenarios, file);
    ValidateEventReferences(events, data.Build());
    if (!source) CheckNew(file.parent_path(), data.eventID);
    SaveJsonDocument(file, source, ScenarioJson(data), Dirty());
    baseline = data;
}

void PhaseFile::Open(const fs::path& scene)
{
    PhaseFile draft;
    draft.file = DefinitionPaths::SceneFileIn(scene, DefinitionPaths::SceneFile::Phases);
    draft.placements = ReadScenePlacements(scene);
    if (fs::exists(draft.file))
    {
        draft.source = Read(draft.file);
        draft.data = ParsePhases(*draft.source);
        draft.baseline = draft.data;
    }
    else
    {
        draft.data.initial = "Start";
        draft.data.phases.try_emplace("Start");
    }
    *this = std::move(draft);
}

std::vector<std::string> PhaseFile::UnknownTargets(const PhaseDefinition& phase, bool enemy) const
{
    std::vector<std::string> result;
    const auto& ids = enemy ? placements.spawners : placements.npcs;
    auto collect = [&](const auto& states) {
        for (const auto& [id, state] : states)
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) result.push_back(id);
    };
    if (enemy) collect(phase.spawners);
    else collect(phase.npcs);
    return result;
}

void PhaseFile::Save(const DefinitionPaths& paths, const EventRegistry& events)
{
    if (!paths.IsSceneDestination(file, DefinitionPaths::SceneFile::Phases))
        throw std::invalid_argument("Invalid phase destination");
    const auto current = ReadScenePlacements(file.parent_path());
    if (current.missingIDs)
        throw std::invalid_argument("Missing spawner ID or NPC target ID.");
    const auto catalog = SceneDefinitionResolver::ReadScenarios(paths.Directory(DefinitionPaths::Scenarios));
    data.ValidateDependencies(events,current.spawners,current.npcs,[&](const std::string& id) {
        const auto it = catalog.definitions.find(id);
        if (it == catalog.definitions.end()) throw std::invalid_argument("Unavailable scenario eventID: " + id);
        return it->second;
    });
    SaveJsonDocument(file, source, PhasesJson(data), Dirty());
    baseline = data;
}
}
