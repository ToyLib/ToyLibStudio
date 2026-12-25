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

void CameraOptions::ChangeActor(Json& lookAt, const std::string& id) const
{
    lookAt["actor"] = id;
    const auto it = actors.find(id);
    if (it != actors.end() && lookAt.contains("marker"))
    {
        const auto& markers = it->second.markers;
        if (std::ranges::find(markers, lookAt.at("marker").get<std::string>()) == markers.end())
        {
            lookAt.erase("marker");
        }
    }
}

namespace {
Json Read(const fs::path& file)
{
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot open scenario");
    }
    return Json::parse(input);
}

void TransferRoute(Json& from, Json& to)
{
    for (const auto* key : {"next", "signal"})
    {
        if (from.contains(key))
        {
            to[key] = from.at(key);
            from.erase(key);
        }
    }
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
    baseline = nullptr;
    data = {{"eventID", eventID}, {"start", "start"},
            {"nodes", Json::array({{{"id", "start"}, {"text", ""}}})}};
}

void Document::Open(const fs::path& path)
{
    auto json = Read(path);
    toy::kit::ParseScenario(json.dump());
    file = path;
    data = baseline = std::move(json);
}

void Document::Save()
{
    toy::kit::ParseScenario(data.dump());
    if (baseline.is_null())
    {
        CheckNew(file.parent_path(), data.at("eventID").get<std::string>());
        if (!JsonHelper::CreateNewFile(file, data))
        {
            throw std::runtime_error("Could not create the scenario file.");
        }
        baseline = data;
        return;
    }
    if (Read(file) != baseline)
    {
        throw std::runtime_error("File changed on disk. Reload before saving.");
    }
    if (Dirty() && !JsonHelper::ReplaceWithBackup(file, data))
    {
        throw std::runtime_error("Backup or save failed");
    }
    baseline = data;
}

int Document::Find(const std::string& id) const
{
    const auto& nodes = data.at("nodes");
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
    {
        if (nodes[i].at("id") == id)
        {
            return i;
        }
    }
    return -1;
}

int Document::Add()
{
    int n = 1;
    while (Find("node" + std::to_string(n)) >= 0)
    {
        ++n;
    }
    auto& nodes = data.at("nodes");
    nodes.push_back({{"id", "node" + std::to_string(n)}, {"text", ""}});
    return static_cast<int>(nodes.size()) - 1;
}

void Document::Rename(int index, const std::string& id)
{
    auto& nodes = data.at("nodes");
    auto& current = nodes.at(index).at("id").get_ref<std::string&>();
    if (current == id)
    {
        return;
    }
    if (id.empty() || Find(id) >= 0)
    {
        throw std::runtime_error("Enter a unique, non-empty node ID.");
    }
    if (data.at("start") == current)
    {
        data["start"] = id;
    }
    for (auto& node : nodes)
    {
        if (node.value("next", "") == current)
        {
            node["next"] = id;
        }
        if (node.contains("choices"))
        {
            for (auto& choice : node["choices"])
            {
                if (choice.value("next", "") == current)
                {
                    choice["next"] = id;
                }
            }
        }
    }
    current = id;
}

void Document::Remove(int index)
{
    auto& nodes = data.at("nodes");
    const auto id = nodes.at(index).at("id").get<std::string>();
    if (data.at("start") == id)
    {
        throw std::runtime_error("Set another start node first.");
    }
    for (const auto& node : nodes)
    {
        if (node.at("id") == id)
        {
            continue;
        }
        auto check = [&](const Json& route) {
            if (route.value("next", "") == id)
            {
                throw std::runtime_error("Disconnect the link from " + node.at("id").get<std::string>() + " first.");
            }
        };
        check(node);
        if (node.contains("choices"))
        {
            for (const auto& choice : node.at("choices"))
            {
                check(choice);
            }
        }
    }
    nodes.erase(nodes.begin() + index);
}

void Document::AddChoice(int index)
{
    auto& node = data.at("nodes").at(index);
    Json choice = {{"text", ""}};
    if (!node.contains("choices"))
    {
        TransferRoute(node, choice);
    }
    node["choices"].push_back(std::move(choice));
}

void Document::MoveChoiceUp(int index, int choice)
{
    auto& node = data.at("nodes").at(index);
    auto& choices = node.at("choices");
    choices.at(choice).swap(choices.at(choice - 1));
    const int selected = node.value("defaultChoice", 0);
    if (selected == choice)
    {
        node["defaultChoice"] = choice - 1;
    }
    else if (selected == choice - 1)
    {
        node["defaultChoice"] = choice;
    }
}

void Document::RemoveChoice(int index, int choice)
{
    auto& node = data.at("nodes").at(index);
    auto& choices = node.at("choices");
    if (choices.size() == 1)
    {
        TransferRoute(choices.at(choice), node);
        node.erase("choices");
        node.erase("defaultChoice");
    }
    else
    {
        choices.erase(choices.begin() + choice);
        const int selected = node.value("defaultChoice", 0);
        if (selected == choice)
        {
            node.erase("defaultChoice");
        }
        else if (selected > choice)
        {
            node["defaultChoice"] = selected - 1;
        }
    }
}

void Preview::Start(const Json& data, const std::string& from)
{
    auto parsed = toy::kit::ParseScenario(data.dump());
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
        draft.data = Read(draft.file);
        toy::kit::ParsePhases(draft.data.dump());
        draft.baseline = draft.data;
    }
    else
    {
        draft.data = {{"initial", "Start"}, {"phases", {{"Start", Json::object()}}}};
    }
    *this = std::move(draft);
}

void PhaseDraft::Rename(const std::string& from, const std::string& to)
{
    auto& phases = data.at("phases");
    if (from == to)
    {
        return;
    }
    if (to.find_first_not_of(" \t\n\r") == std::string::npos || phases.contains(to))
    {
        throw std::invalid_argument("Enter a unique phase ID.");
    }
    phases[to] = phases.at(from);
    phases.erase(from);
    if (data.at("initial") == from)
    {
        data["initial"] = to;
    }
    for (auto& phase : phases)
    {
        if (phase.contains("transitions"))
        {
            for (auto& route : phase.at("transitions"))
            {
                if (route.at("next") == from)
                {
                    route["next"] = to;
                }
            }
        }
    }
}

void PhaseDraft::Remove(const std::string& id)
{
    if (data.at("initial") == id)
    {
        throw std::invalid_argument("Choose another initial phase first.");
    }
    for (const auto& [name, phase] : data.at("phases").items())
    {
        if (name != id && phase.contains("transitions"))
        {
            for (const auto& route : phase.at("transitions"))
            {
                if (route.at("next") == id)
                {
                    throw std::invalid_argument("Remove the incoming transition from " + name);
                }
            }
        }
    }
    data.at("phases").erase(id);
}

std::vector<std::string> PhaseDraft::UnknownTargets(const Json& phase, bool enemy) const
{
    std::vector<std::string> result;
    const auto& ids = enemy ? spawners : npcs;
    auto states = phase.find(enemy ? "spawners" : "npcs");
    if (states != phase.end())
    {
        for (const auto& [id, state] : states->items())
        {
            if (std::find(ids.begin(), ids.end(), id) == ids.end()) result.push_back(id);
        }
    }
    return result;
}

void PhaseDraft::SetState(Json& phase, bool enemy, const std::string& id, const std::string& state)
{
    const auto* key = enemy ? "spawners" : "npcs";
    if (state == (enemy ? "Inactive" : "Absent"))
    {
        if (phase.contains(key))
        {
            phase.at(key).erase(id);
            if (phase.at(key).empty()) phase.erase(key);
        }
        return;
    }
    phase[key][id] = state;
}

void PhaseDraft::Save(const std::vector<Entry>& scenarios)
{
    const auto parsed = toy::kit::ParsePhases(data.dump());
    PhaseDraft current;
    ReadPlacementIDs(current, file.parent_path());
    if (current.missingIDs)
        throw std::invalid_argument("Set Spawner ID and NPC Target ID in Layout Designer before saving.");
    parsed.ValidateTargets(current.spawners, current.npcs);
    for (const auto& [id, phase] : parsed.phases)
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
    if (!baseline.is_null() && Read(file) != baseline)
    {
        throw std::runtime_error("File changed on disk. Reload before saving.");
    }
    if (Dirty() && !(baseline.is_null() ? JsonHelper::CreateNewFile(file, data)
                                       : JsonHelper::ReplaceWithBackup(file, data)))
    {
        throw std::runtime_error("Could not save Phases.json");
    }
    baseline = data;
}
} // namespace scenario_designer
