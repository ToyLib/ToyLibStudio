#include "KitScenario/ScenarioDocument.h"
#include "KitPhase/PhaseDesc.h"
#include "Document.h"
#include "KitCharacter/CharacterCatalog.h"
#include "KitScene/SceneLayoutDocument.h"
#include "KitScene/EnvironmentDocument.h"
#include "../../../Game/ProjectData.h"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <utility>

namespace flow_designer {
EnvironmentOptions ScanEnvironments(const fs::path& assets)
{
    EnvironmentOptions options;
    const game_entry::ProjectData paths(assets);
    const auto root = paths.Directory(toy::kit::DefinitionPaths::Scenes);
    std::error_code ec;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_directory(ec) || it->is_symlink(ec))
        {
            continue;
        }
        const auto scene = it->path().filename().string();
        for (const auto& id : toy::kit::EnvironmentDocument::ListPresets(paths, scene))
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
    std::map<std::string, std::map<std::string, std::string>> roles;
    const game_entry::ProjectData paths(assets);
    for (const auto& file : paths.Files(toy::kit::DefinitionPaths::Scenes, {".json"}))
    {
        const fs::path path(std::u8string(file.begin(), file.end()));
        if (path.filename() != toy::kit::DefinitionPaths::SceneFilename(toy::kit::DefinitionPaths::SceneFile::Layout))
        {
            continue;
        }
        if (const auto scene = toy::kit::LoadSceneLayout((paths.Resolve(path)).string()))
        {
            if (const auto& staging = scene->desc.staging)
            {
                for (const auto& npc : scene->desc.npcs)
                    if (staging->Contains(npc.targetId))
                        roles[path.parent_path().filename().string()][npc.targetId] = npc.type;
            }
            for (const auto& marker : scene->desc.markers)
            {
                options.scenes[path.parent_path().filename().string()].push_back(marker.id);
            }
        }
    }
    for (const auto& [id, entry] : toy::kit::character::ScanCharacters(paths))
    {
        const auto data = toy::kit::character::ReadCharacter(paths.Resolve(entry.path));
        auto& actor = options.actors[id];
        actor.name = entry.name;
        for (const auto& marker : data.markers)
        {
            actor.markers.push_back(marker.id);
        }
    }
    for (const auto& [scene, cast] : roles)
    {
        auto& choices = options.casts[scene];
        for (const auto& [role, type] : cast)
            if (auto it = options.actors.find(type); it != options.actors.end()) choices[role] = it->second;
    }
    return options;
}

void CameraOptions::ChangeActor(toy::kit::ScenarioCamera& lookAt, const std::string& id, const std::string& scene) const
{
    lookAt.actor = id;
    const auto& choices = ActorsFor(scene);
    const auto it = choices.find(id);
    if (it != choices.end() && !lookAt.marker.empty())
    {
        const auto& markers = it->second.markers;
        if (std::ranges::find(markers, lookAt.marker) == markers.end())
        {
            lookAt.marker.clear();
        }
    }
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
        event = route.emission ? route.emission->event : std::string{};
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

} // namespace flow_designer
