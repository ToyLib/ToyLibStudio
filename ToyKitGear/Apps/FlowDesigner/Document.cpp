#include "GearUI/Text.h"
#include "KitScenario/ScenarioDocument.h"
#include "KitScenario/Phase/PhaseDesc.h"
#include "Document.h"
#include "KitCore/Flow/FlowProject.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "KitScene/Environment/EnvironmentDocument.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <algorithm>
#include <map>
#include <stdexcept>
#include <utility>

namespace flow_designer {
EnvironmentOptions ScanEnvironments(const toy::kit::DefinitionPaths& paths)
{
    EnvironmentOptions options;
    for (const auto& scene : toy::kit::SceneCatalog(paths).ids)
    {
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

CameraOptions CameraOptions::Scan(const toy::kit::DefinitionPaths& paths)
{
    CameraOptions options;
    std::map<std::string, std::map<std::string, std::string>> roles;
    for (const auto& file : paths.Files(toy::kit::DefinitionPaths::Scenes, {".json"}))
    {
        const fs::path path(std::u8string(file.begin(), file.end()));
        if (path.filename() != toy::kit::DefinitionPaths::SceneFilename(toy::kit::DefinitionPaths::SceneFile::Layout))
        {
            continue;
        }
        if (const auto scene = toy::kit::LoadSceneLayout((paths.Source(path)).string()))
        {
            if (const auto& staging = scene->desc.staging)
            {
                for (const auto& npc : scene->desc.npcs)
                {
                    if (staging->Contains(npc.targetId))
                    {
                        roles[path.parent_path().filename().string()][npc.targetId] = npc.type;
                    }
                }
            }
            for (const auto& marker : scene->desc.markers)
            {
                options.scenes[path.parent_path().filename().string()].push_back(marker.id);
            }
        }
    }
    for (const auto& [id, entry] : toy::kit::character::ScanCharacters(paths))
    {
        const auto& data = entry.data;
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
        {
            if (auto it = options.actors.find(type); it != options.actors.end())
            {
                choices[role] = it->second;
            }
        }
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
        throw std::runtime_error(toy::kit::gear::Tr("Unknown preview node: ") + from);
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

void PhaseDraft::LinkDraft(const std::string& phase, toy::kit::PhaseScenario trigger)
{
    auto& rows = data.phases.at(phase).events;
    rows.push_back(std::move(trigger));
    draftLink = DraftScenarioLink{phase, rows.back().scenario, rows.size()-1};
}

void PhaseDraft::DiscardDraft()
{
    auto link = std::exchange(draftLink, {});
    if (!link || !data.phases.contains(link->phase))
    {
        return;
    }
    auto& rows = data.phases.at(link->phase).events;
    if (link->index < rows.size() && rows[link->index].scenario == link->scenario)
    {
        rows.erase(rows.begin() + link->index);
    }
}

void PhaseDraft::RenamePhase(const std::string& from, const std::string& to)
{
    data.Rename(from,to);
    if (draftLink && draftLink->phase == from)
    {
        draftLink->phase = to;
    }
}

void PhaseDraft::RemovePhase(const std::string& id)
{
    data.Remove(id);
    if (draftLink && draftLink->phase == id)
    {
        draftLink.reset();
    }
}

void PhaseDraft::MoveTriggerUp(const std::string& phase, size_t index)
{
    auto& rows = data.phases.at(phase).events;
    if (!index || index >= rows.size())
    {
        return;
    }
    std::swap(rows[index],rows[index-1]);
    if (!draftLink || draftLink->phase != phase)
    {
        return;
    }
    if (draftLink->index == index)
    {
        --draftLink->index;
    }
    else if (draftLink->index == index-1)
    {
        ++draftLink->index;
    }
}

void PhaseDraft::RemoveTrigger(const std::string& phase, size_t index)
{
    auto& rows = data.phases.at(phase).events;
    if (index >= rows.size())
    {
        return;
    }
    rows.erase(rows.begin()+index);
    if (!draftLink || draftLink->phase != phase)
    {
        return;
    }
    if (draftLink->index == index)
    {
        draftLink.reset();
    }
    else if (draftLink->index > index)
    {
        --draftLink->index;
    }
}

} // namespace flow_designer
