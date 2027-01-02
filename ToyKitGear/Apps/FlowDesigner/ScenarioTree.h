#pragma once
#include "GearUI/Text.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "PhaseEditor.h"
#include <set>

namespace flow_designer {
enum class ScenarioScope { Phase, Scene, All, Unreferenced };

// 未選択のシーンは保存済みの構成を使い、編集中のシーンだけ下書きを優先する。
struct ScenarioTree
{
    std::map<fs::path, toy::kit::PhaseDesc> saved;
    std::map<fs::path, toy::kit::ScenePlacements> placements;
    std::map<fs::path, std::string> errors;
    ScenarioScope scope{ScenarioScope::All};

    void Refresh(const PhaseEditor& editor, const toy::kit::DefinitionPaths& paths)
    {
        saved.clear();
        placements.clear();
        errors.clear();
        for (const auto& scene : editor.scenes)
        {
            try
            {
                const auto file = toy::kit::DefinitionPaths::SceneFileIn(scene, toy::kit::DefinitionPaths::SceneFile::Phases);
                if (!paths.IsSceneDestination(file, toy::kit::DefinitionPaths::SceneFile::Phases))
                {
                    throw std::invalid_argument(toy::kit::gear::Tr("Invalid phase source: ") + file.string());
                }
                if (!fs::exists(file))
                {
                    continue;
                }
                placements.emplace(scene, toy::kit::ReadScenePlacements(paths, scene));
                saved.emplace(scene, toy::kit::ReadPhases(file));
            }
            catch (const std::exception& e) { errors[scene] = e.what(); }
        }
    }

    const toy::kit::ScenePlacements& Placements(const PhaseEditor& editor, const fs::path& scene) const
    {
        if (editor.draft.file.parent_path() == scene)
        {
            return editor.draft.placements;
        }
        return placements.at(scene);
    }

    const toy::kit::PhaseDesc* Data(const PhaseEditor& editor, const fs::path& scene) const
    {
        if (editor.draft.file.parent_path() == scene)
        {
            return &editor.draft.data;
        }
        auto it = saved.find(scene);
        return it == saved.end() ? nullptr : &it->second;
    }

    std::set<std::string> References(const PhaseEditor& editor) const
    {
        std::set<std::string> ids;
        if (scope == ScenarioScope::All)
        {
            return ids;
        }
        for (const auto& scene : editor.scenes)
        {
            if (scope != ScenarioScope::Unreferenced && scene != editor.draft.file.parent_path())
            {
                continue;
            }
            auto data = Data(editor,scene);
            if (!data)
            {
                continue;
            }
            for (const auto& [id,phase] : data->phases)
            {
                if (scope == ScenarioScope::Phase && id != editor.selected)
                {
                    continue;
                }
                for (const auto& row : phase.events)
                {
                    ids.insert(row.scenario);
                }
            }
        }
        return ids;
    }

    bool Visible(const std::string& id, const std::set<std::string>& refs) const
    {
        if (scope == ScenarioScope::All)
        {
            return true;
        }
        if (scope == ScenarioScope::Unreferenced)
        {
            return errors.empty() && !refs.contains(id);
        }
        return refs.contains(id);
    }

    static std::vector<std::string> Speakers(const PhaseEditor& editor)
    {
        std::vector<std::string> result;
        const auto& phase = editor.draft.data.phases.at(editor.selected);
        for (const auto& id : editor.draft.placements.npcs)
        {
            if (editor.draft.placements.interactions.contains(id) && phase.Present(id) && std::ranges::none_of(phase.events, [&](const auto& trigger) {
                return trigger.target == id;
            }))
            {
                result.push_back(id);
            }
        }
        return result;
    }
};
}
