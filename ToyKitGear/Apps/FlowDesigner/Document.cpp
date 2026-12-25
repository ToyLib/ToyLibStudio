#include "KitPhase/PhaseDesc.h"
#include "Document.h"
#include "KitCharacter/CharacterCatalog.h"
#include "KitScene/SceneLayoutDocument.h"
#include "KitScene/SceneEnvironment.h"
#include "KitStudio/GearPaths.h"
#include "KitStudio/JsonDocument.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <stdexcept>
#include <utility>

namespace flow_designer {
EnvironmentOptions ScanEnvironments(const fs::path& assets)
{
    EnvironmentOptions options;
    const toy::kit::GearPaths paths(assets);
    const auto root = paths.Directory(toy::kit::GearPaths::Scenes);
    std::error_code ec;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_directory(ec) || it->is_symlink(ec))
        {
            continue;
        }
        const auto scene = it->path().filename().string();
        for (const auto& id : toy::kit::SceneEnvironment::ListPresets(assets.string(), scene))
        {
            if (id != "Default")
            {
                options[id].push_back(scene);
            }
        }
    }
    for (auto& [id, scenes] : options)
    {
        std::sort(scenes.begin(), scenes.end());
    }
    return options;
}

CameraOptions CameraOptions::Scan(const fs::path& assets)
{
    CameraOptions options;
    const toy::kit::GearPaths paths(assets);
    for (const auto& file : paths.Files(toy::kit::GearPaths::Scenes, {".json"}))
    {
        const fs::path path(std::u8string(file.begin(), file.end()));
        if (path.filename() != "Layout.json")
        {
            continue;
        }
        if (const auto scene = toy::kit::LoadSceneLayout((paths.Resolve(path)).string()))
        {
            for (const auto& marker : scene->desc.markers)
            {
                options.scenes[path.parent_path().filename().string()].push_back(marker.id);
            }
        }
    }
    for (const auto& [id, entry] : toy::kit::character::ScanCharacters(assets))
    {
        const auto data = toy::kit::character::ReadCharacter(paths.Resolve(entry.path));
        auto& actor = options.actors[id];
        actor.name = entry.name;
        for (const auto& marker : data.markers)
        {
            actor.markers.push_back(marker.id);
        }
    }
    return options;
}

void CameraOptions::ChangeActor(toy::kit::ScenarioCamera& lookAt, const std::string& id) const
{
    lookAt.actor = id;
    const auto it = actors.find(id);
    if (it != actors.end() && !lookAt.marker.empty())
    {
        const auto& markers = it->second.markers;
        if (std::ranges::find(markers, lookAt.marker) == markers.end())
        {
            lookAt.marker.clear();
        }
    }
}

namespace {
std::string Read(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open scenario");
    }
    return std::string(std::istreambuf_iterator<char>(input), {});
}

} // namespace

namespace {
void CheckNew(const fs::path& root, const std::string& id)
{
    if (!toy::kit::GearPaths::ValidId(id))
    {
        throw std::runtime_error("Start with a letter. Use A-Z, a-z, 0-9 and single underscores.");
    }
    if (fs::exists(root / (id + ".json")))
    {
        throw std::runtime_error("A file with that name already exists.");
    }
    for (const auto& entry : ScanScenarios(root))
    {
        if (entry.id == id)
        {
            throw std::runtime_error("This scenario ID is already in use.");
        }
    }
}
} // namespace

void Document::New(const fs::path& root, const std::string& eventID)
{
    CheckNew(root, eventID);
    file = root / (eventID + ".json");
    baseline = {};
    source.reset();
    data = {};
    data.eventID = eventID;
    data.start = "start";
    auto& node = data.nodes.emplace_back();
    node.id = data.start;
    node.routes.emplace_back();
}

void Document::Open(const fs::path& path)
{
    auto json = Read(path);
    auto parsed = toy::kit::ParseScenarioDocument(json);
    file = path;
    source = std::move(json);
    data = baseline = std::move(parsed);
}

void Document::Save(const toy::kit::EventRegistry& events)
{
    toy::kit::ValidateEventReferences(events, data.Build());
    if (!source) CheckNew(file.parent_path(), data.eventID);
    toy::kit::SaveJsonDocument(file, source, toy::kit::ScenarioJson(data), Dirty());
    baseline = data;
}

void Preview::Start(const toy::kit::ScenarioDocument& data, const toy::kit::EventRegistry& events, const std::string& from)
{
    auto parsed = data.Build();
    toy::kit::ValidateEventReferences(events, parsed);
    if (!from.empty() && !parsed.lines.contains(from))
    {
        throw std::runtime_error("Unknown preview node: " + from);
    }
    scenario = std::move(parsed);
    history = {from.empty() ? scenario.start : from};
    Restart();
}

void Preview::Advance(size_t choice)
{
    if (finished)
    {
        return;
    }
    const auto& route = Line().routes.at(choice);
    if (!route.next.empty())
    {
        history.push_back(route.next);
    }
    else
    {
        event = route.event;
        finished = true;
    }
}

void Preview::Back()
{
    if (!finished && history.size() > 1)
    {
        history.pop_back();
    }
    event.clear();
    finished = false;
}

void Preview::Restart()
{
    history.resize(1);
    event.clear();
    finished = false;
}

namespace {
void ReadPlacementIDs(PhaseDraft& draft, const fs::path& scene)
{
    if (auto layout = toy::kit::LoadSceneLayout((scene / "Layout.json").string()))
    {
        for (const auto& npc : layout->desc.npcs)
        {
            if (npc.targetId.empty()) draft.missingIDs = true;
            else draft.npcs.push_back(npc.targetId);
        }
        for (const auto& spawner : layout->desc.spawners)
        {
            if (spawner.id.empty()) draft.missingIDs = true;
            else draft.spawners.push_back(spawner.id);
        }
    }
    else if (fs::exists(scene / "Layout.json"))
    {
        throw std::runtime_error("Invalid Layout.json");
    }
}
} // namespace

void PhaseDraft::LinkDraft(const std::string& phase, toy::kit::PhaseTalk talk)
{
    auto& rows = data.phases.at(phase).events;
    rows.push_back(std::move(talk));
    newTalk = NewTalk{phase, rows.back().scenario, rows.size()-1};
}

void PhaseDraft::DiscardDraft()
{
    auto link = std::exchange(newTalk, {});
    if (!link || !data.phases.contains(link->phase)) return;
    auto& rows = data.phases.at(link->phase).events;
    if (link->index < rows.size() && rows[link->index].scenario == link->scenario)
        rows.erase(rows.begin() + link->index);
}

void PhaseDraft::RenamePhase(const std::string& from, const std::string& to)
{
    data.Rename(from,to);
    if (newTalk && newTalk->phase == from) newTalk->phase = to;
}

void PhaseDraft::RemovePhase(const std::string& id)
{
    data.Remove(id);
    if (newTalk && newTalk->phase == id) newTalk.reset();
}

void PhaseDraft::MoveTalkUp(const std::string& phase, size_t index)
{
    auto& rows = data.phases.at(phase).events;
    if (!index || index >= rows.size()) return;
    std::swap(rows[index],rows[index-1]);
    if (!newTalk || newTalk->phase != phase) return;
    if (newTalk->index == index) --newTalk->index;
    else if (newTalk->index == index-1) ++newTalk->index;
}

void PhaseDraft::RemoveTalk(const std::string& phase, size_t index)
{
    auto& rows = data.phases.at(phase).events;
    if (index >= rows.size()) return;
    rows.erase(rows.begin()+index);
    if (!newTalk || newTalk->phase != phase) return;
    if (newTalk->index == index) newTalk.reset();
    else if (newTalk->index > index) --newTalk->index;
}

void PhaseDraft::Open(const fs::path& scene)
{
    PhaseDraft draft;
    draft.file = scene / "Phases.json";
    ReadPlacementIDs(draft, scene);
    if (fs::exists(draft.file))
    {
        draft.source = Read(draft.file);
        draft.data = toy::kit::ParsePhases(*draft.source);
        draft.baseline = draft.data;
    }
    else
    {
        draft.data.initial = "Start";
        draft.data.phases.try_emplace("Start");
    }
    *this = std::move(draft);
}

std::vector<std::string> PhaseDraft::UnknownTargets(const toy::kit::PhaseDefinition& phase, bool enemy) const
{
    std::vector<std::string> result;
    const auto& ids = enemy ? spawners : npcs;
    auto collect = [&](const auto& states) {
        for (const auto& [id, state] : states)
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) result.push_back(id);
    };
    if (enemy) collect(phase.spawners);
    else collect(phase.npcs);
    return result;
}

void PhaseDraft::Save(const std::vector<Entry>& scenarios, const toy::kit::EventRegistry& events)
{
    toy::kit::ValidateEventReferences(events, data);
    auto output = toy::kit::PhasesJson(data);
    PhaseDraft current;
    ReadPlacementIDs(current, file.parent_path());
    if (current.missingIDs)
        throw std::invalid_argument("Set Spawner ID and NPC Target ID in Layout Designer before saving.");
    data.ValidateReferences(current.spawners, current.npcs, [&](const std::string& id) {
        return std::ranges::any_of(scenarios, [&](const Entry& entry) {
            return entry.id == id && entry.error.empty();
        });
    });
    toy::kit::SaveJsonDocument(file, source, std::move(output), Dirty());
    baseline = data;
}
} // namespace flow_designer
