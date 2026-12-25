#include "KitPhase/PhaseDesc.h"
#include "Document.h"
#include "KitCharacter/CharacterCatalog.h"
#include "KitScene/SceneLayoutDocument.h"
#include "KitScene/SceneEnvironment.h"
#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <stdexcept>

namespace scenario_designer {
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

void SaveDocument(const fs::path& file, std::optional<std::string>& source, std::string output, bool dirty)
{
    using Json = nlohmann::json;
    if (source)
    {
        const auto current = Read(file);
        if (current != *source && Json::parse(current) != Json::parse(*source))
            throw std::runtime_error("File changed on disk. Reload before saving.");
    }
    if (!dirty) return;
    const auto json = Json::parse(output);
    if (!(source ? JsonHelper::ReplaceWithBackup(file, json) : JsonHelper::CreateNewFile(file, json)))
        throw std::runtime_error("Backup or save failed: " + file.string());
    source = std::move(output);
}
} // namespace

std::vector<Entry> Scan(const fs::path& root)
{
    std::vector<Entry> entries;
    std::map<std::string, int> counts;
    if (!fs::exists(root))
    {
        return entries;
    }
    for (const auto& file : fs::recursive_directory_iterator(root))
    {
        if (!file.is_regular_file() || file.path().extension() != ".json")
        {
            continue;
        }
        Entry entry{file.path(), {}, {}};
        try
        {
            entry.id = toy::kit::LoadScenario(file.path()).eventID;
            ++counts[entry.id];
        }
        catch (const std::exception& e)
        {
            entry.error = e.what();
        }
        entries.push_back(std::move(entry));
    }
    for (auto& entry : entries)
    {
        if (counts[entry.id] > 1)
        {
            entry.error = "Duplicate eventID";
        }
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        return a.id == b.id ? a.file < b.file : a.id < b.id;
    });
    return entries;
}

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
    for (const auto& entry : Scan(root))
    {
        if (entry.id == id)
        {
            throw std::runtime_error("This event ID is already in use.");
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

void Document::Save()
{
    if (!source) CheckNew(file.parent_path(), data.eventID);
    SaveDocument(file, source, toy::kit::ScenarioJson(data), Dirty());
    baseline = data;
}

void Preview::Start(const toy::kit::ScenarioDocument& data, const std::string& from)
{
    auto parsed = data.Build();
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
        signal = route.signal;
        finished = true;
    }
}

void Preview::Back()
{
    if (!finished && history.size() > 1)
    {
        history.pop_back();
    }
    signal.clear();
    finished = false;
}

void Preview::Restart()
{
    history.resize(1);
    signal.clear();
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

void PhaseDraft::Save(const std::vector<Entry>& scenarios)
{
    auto output = toy::kit::PhasesJson(data);
    PhaseDraft current;
    ReadPlacementIDs(current, file.parent_path());
    if (current.missingIDs)
        throw std::invalid_argument("Set Spawner ID and NPC Target ID in Layout Designer before saving.");
    data.ValidateTargets(current.spawners, current.npcs);
    for (const auto& [id, phase] : data.phases)
    {
        for (const auto& talk : phase.events)
        {
            if (std::none_of(scenarios.begin(), scenarios.end(), [&](const Entry& e) {
                return e.id == talk.scenario && e.error.empty();
            }))
            {
                throw std::invalid_argument("Unknown scenario: " + talk.scenario);
            }
        }
    }
    SaveDocument(file, source, std::move(output), Dirty());
    baseline = data;
}
} // namespace scenario_designer
