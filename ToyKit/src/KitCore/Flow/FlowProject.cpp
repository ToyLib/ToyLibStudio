#include "KitCore/Flow/FlowJson.h"
#include "KitCharacter/Definition/CharacterFile.h"
#include "KitWorld/Object/ObjectJson.h"
#include "KitStudio/Asset/AssetReferences.h"
#include "KitScenario/ScenarioJson.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "KitScenario/Direction/DirectionDocument.h"
#include "../../KitStudio/Document/JsonDocument.h"
#include <algorithm>
#include "KitCore/Flow/FlowProject.h"
#include <set>
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <stdexcept>

namespace toy::kit {
namespace fs = std::filesystem;

std::string ScenarioTransition::Warning(const EventRegistry& events) const
{
    const auto* desc = events.Find(signal.name);
    if (!desc)
    {
        return {};
    }
    const auto scope = signal.scope.value_or(desc->defaultScope);
    if (!ScopeMismatch(transition.use,scope))
    {
        return {};
    }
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
        if (!scene.phases)
        {
            continue;
        }
        const auto phaseRoutes = CollectEventReferences(*scene.phases);
        for (const auto& [phaseID,phase] : scene.phases->phases)
        {
            std::set<std::string> seen;
            for (const auto& trigger : phase.events)
            {
                auto it = scenarios.find(trigger.scenario);
                if (it == scenarios.end() || !seen.insert(trigger.scenario).second)
                {
                    continue;
                }
                for (const auto& signal : CollectEventReferences(it->second))
                {
                    auto match = [&](const auto& routes, const auto& owner) {
                        for (const auto& route : routes)
                        {
                            if (route.use != EventUse::SceneSlot && route.location.ownerID == owner && route.name == signal.name &&
                                EventFilter{route.name,route.fields,route.count}.Matches(
                                    Event{.name=signal.name,.payload=signal.fields}))
                            {
                                result.push_back({sceneID,phaseID,signal,route});
                            }
                        }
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
    {
        if (!scenes.contains(id))
        {
            throw std::invalid_argument("Unknown scene: " + id);
        }
    }

    for (const auto& [id,scene] : scenes)
    {
        if (!scene.phases)
        {
            continue;
        }
        try
        {
            const auto& ids = scene.placements;
            if (ids.missingIDs)
            {
                throw std::invalid_argument("Missing placement IDs");
            }
            scene.phases->Validate();
            ValidateDropPhases(*scene.phases, ids.dropPools, ids.interactions);
            ValidateEventReferences(events,*scene.phases);
            scene.phases->ValidateInteractions(ids.interactions, ids.objectTypes, [&](const auto& key) {
                return scenarios.contains(key);
            });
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
        if (scenario.eventID != id)
        {
            throw std::invalid_argument("Mismatched scenario ID: " + id);
        }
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

ScenePlacements ReadScenePlacements(const DefinitionPaths& paths, const fs::path& scene)
{
    ScenePlacements ids;
    const auto file = DefinitionPaths::SceneFileIn(scene, DefinitionPaths::SceneFile::Layout);
    if (!paths.IsSceneDestination(file, DefinitionPaths::SceneFile::Layout))
    {
        throw std::invalid_argument("Invalid layout source");
    }
    std::string error;
    const auto layout = OpenSceneLayout(file.string(), error);
    if (!layout)
    {
        throw std::invalid_argument("Invalid layout: " + file.string() + ": " + error);
    }
    if (layout->isNew)
    {
        return ids;
    }
    for (const auto& npc : layout->desc.npcs)
    {
        if (npc.targetId.empty())
        {
            ids.missingIDs = true;
        }
        else
        {
            ids.npcs.push_back(npc.targetId);
        }
    }
    // Flow 編集ではモデルのロードを必要としない。配置が参照する型だけを読む。
    std::set<std::string> loaded;
    for (const auto& path : paths.Files(DefinitionPaths::Characters, {".json"}))
    {
        const fs::path relative(std::u8string(path.begin(), path.end()));
        const auto type = relative.stem().string();
        if (std::ranges::none_of(layout->desc.npcs, [&](const auto& npc) { return npc.type == type; }))
        {
            continue;
        }
        const auto data = character::ReadCharacter(paths.JsonSource(DefinitionPaths::Characters, relative));
        if (data.id != type || !loaded.insert(type).second)
        {
            throw std::invalid_argument("Invalid or duplicate character ID: " + type);
        }
        if (!data.interaction)
        {
            continue;
        }
        for (const auto& npc : layout->desc.npcs)
        {
            if (npc.type == type)
            {
                ids.interactions.emplace(npc.targetId, *data.interaction);
            }
        }
    }
    ids.dropPools = layout->desc.dropPools;
    const DefinitionFiles objects(paths, DefinitionPaths::Objects);
    for (const auto& [key, file] : objects.Entries())
    {
        const auto type = "Object/" + key;
        if (std::ranges::none_of(layout->desc.staticObjects, [&](const auto& item) { return item.type == type; }) &&
            std::ranges::none_of(ids.dropPools, [&](const auto& pool) { return pool.object == type; }))
        {
            continue;
        }
        const auto data = ReadProjectObject(paths, paths.JsonSource(DefinitionPaths::Objects, objects.Require(key)));
        if (!data.interaction)
        {
            continue;
        }
        ids.objectTypes.emplace(type, type);
        ids.interactions.emplace(type, *data.interaction);
        for (const auto& item : layout->desc.staticObjects)
        {
            if (item.type != type)
            {
                continue;
            }
            if (item.targetId.empty())
            {
                ids.missingIDs = true;
                continue;
            }
            ids.interactions.emplace(item.targetId, *data.interaction);
            ids.objectTypes.emplace(item.targetId, type);
        }
    }
    for (const auto& spawner : layout->desc.spawners)
    {
        if (spawner.id.empty())
        {
            ids.missingIDs = true;
        }
        else if (!spawner.points.empty())
        {
            ids.spawners.push_back(spawner.id);
        }
    }
    return ids;
}

FlowProject ReadFlowProject(const DefinitionPaths& paths)
{
    FlowProject result;
    result.flow = ReadFlow(paths.Source(DefinitionPaths::Flow()));
    auto catalog = ReadScenarios(paths);
    for (const auto& entry : catalog.files)
    {
        if (!entry.error.empty())
        {
            throw std::invalid_argument(entry.file.string() + ": " + entry.error);
        }
    }
    result.scenarios = std::move(catalog.definitions);
    for (const auto& id : SceneCatalog(paths, {}, &result.flow).ids)
    {
        auto& scene = result.scenes[id];
        const auto dir = paths.Resolve(DefinitionPaths::Scene(id));
        const auto file = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Phases));
        scene.phases = LoadPhases(file);
        if (scene.phases)
        {
            scene.placements = ReadScenePlacements(paths, dir);
        }
    }
    return result;
}

SceneCatalog::SceneCatalog(const DefinitionPaths& paths, const std::vector<std::string>& registered, const FlowDefinition* loaded)
{
    const auto root = paths.SourceDirectory(DefinitionPaths::Scenes);
    std::optional<FlowDefinition> disk;
    if (!loaded && paths.Enabled())
    {
        disk = LoadFlow(paths.Source(DefinitionPaths::Flow()));
        if (disk)
        {
            loaded = &*disk;
        }
    }
    if (loaded)
    {
        for (const auto& [id, node] : loaded->scenes)
        {
            ids.push_back(id);
        }
    }
    for (const auto& id : registered)
    {
        if (DefinitionPaths::ValidId(id))
        {
            ids.push_back(id);
        }
    }
    if (fs::exists(root))
    {
        for (const auto& entry : fs::directory_iterator(root))
        {
            const auto name = entry.path().filename().generic_u8string();
            std::string id(name.begin(),name.end());
            if (DefinitionPaths::ValidId(id) && !entry.is_symlink() && entry.is_directory())
            {
                ids.push_back(std::move(id));
            }
        }
    }
    std::ranges::sort(ids);
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
}

namespace {
void CheckNew(const DefinitionPaths& paths, const fs::path& root, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::runtime_error("Start with a letter. Use A-Z, a-z, 0-9 and single underscores.");
    }
    paths.RequireJsonFile(DefinitionPaths::Scenarios, root / DefinitionPaths::JsonFile(id));
    if (fs::exists(root / DefinitionPaths::JsonFile(id)))
    {
        throw std::runtime_error("A file with that name already exists.");
    }
    for (const auto& entry : ReadScenarios(paths).files)
    {
        if (entry.id == id)
        {
            throw std::runtime_error("This scenario ID is already in use.");
        }
    }
}
} // namespace

void ScenarioFile::New(const DefinitionPaths& paths, const fs::path& root, const std::string& eventID)
{
    CheckNew(paths, root, eventID);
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

void ScenarioFile::Open(const DefinitionPaths& paths, const fs::path& path)
{
    paths.RequireJsonFile(DefinitionPaths::Scenarios, path);
    auto parsed = ReadScenarioDocument(path, source);
    file = path;
    data = baseline = std::move(parsed);
}

void ScenarioFile::Save(const DefinitionPaths& paths, const EventRegistry& events)
{
    paths.RequireJsonFile(DefinitionPaths::Scenarios, file);
    ValidateEventReferences(events, data.Build());
    if (!source)
    {
        CheckNew(paths, file.parent_path(), data.eventID);
    }
    SaveJsonDocument(file, source, ScenarioJson(data), Dirty());
    baseline = data;
}

void PhaseFile::Open(const DefinitionPaths& paths, const fs::path& scene)
{
    PhaseFile draft;
    draft.file = DefinitionPaths::SceneFileIn(scene, DefinitionPaths::SceneFile::Phases);
    if (!paths.IsSceneDestination(draft.file, DefinitionPaths::SceneFile::Phases))
    {
        throw std::invalid_argument("Invalid phase source");
    }
    draft.placements = ReadScenePlacements(paths, scene);
    if (auto phases = LoadPhases(draft.file, &draft.source))
    {
        draft.data = std::move(*phases);
    }
    else
    {
        draft.data.initial = "Start";
        draft.data.phases.try_emplace("Start");
    }
    // ファイルがないシーンでも、開いた直後の初期値を編集前の状態とする。
    draft.baseline = draft.data;
    *this = std::move(draft);
}

std::vector<std::string> PhaseFile::UnknownTargets(const PhaseDefinition& phase, bool enemy) const
{
    std::vector<std::string> result;
    const auto& ids = enemy ? placements.spawners : placements.npcs;
    auto collect = [&](const auto& states) {
        for (const auto& [id, state] : states)
        {
            if (std::find(ids.begin(), ids.end(), id) == ids.end())
            {
                result.push_back(id);
            }
        }
    };
    if (enemy)
    {
        collect(phase.spawners);
    }
    else
    {
        collect(phase.npcs);
    }
    return result;
}

void PhaseFile::ValidateDirection(const DefinitionPaths& paths) const
{
    const DirectionDocument direction(paths, file.parent_path().filename().string(), DirectionDocument::LoadMode::Edit);
    direction.ValidateReferences(direction.Baseline(), nullptr, &data);
}

void PhaseFile::Save(const DefinitionPaths& paths, const EventRegistry& events)
{
    if (!paths.IsSceneDestination(file, DefinitionPaths::SceneFile::Phases))
    {
        throw std::invalid_argument("Invalid phase destination");
    }
    const auto current = ReadScenePlacements(paths, file.parent_path());
    if (current.missingIDs)
    {
        throw std::invalid_argument("Missing spawner ID or NPC/collectible target ID.");
    }
    const auto catalog = ReadScenarios(paths);
    data.ValidateDependencies(events,current.spawners,current.npcs,[&](const std::string& id) {
        const auto it = catalog.definitions.find(id);
        if (it == catalog.definitions.end())
        {
            throw std::invalid_argument("Unavailable scenario eventID: " + id);
        }
        return it->second;
    });
    ValidateDropPhases(data, current.dropPools, current.interactions);
    data.ValidateInteractions(current.interactions, current.objectTypes, [&](const auto& id) { return catalog.definitions.contains(id); });
    ValidateDirection(paths);
    SaveJsonDocument(file, source, PhasesJson(data), !source || Dirty());
    placements = current;
    baseline = data;
}
}
