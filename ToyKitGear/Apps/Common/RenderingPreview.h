#pragma once

#include "GearUI/Text.h"
#include "KitCore/FlowProject.h"
#include "KitScene/EnvironmentDocument.h"
#include <imgui.h>

namespace toy::kit::gear {

// プレビューの選択は編集中の定義に保存しない。
class RenderingPreview
{
public:
    const toy::kit::CharacterRendering& Rendering() const
    {
        static const toy::kit::CharacterRendering defaults;
        return mEnvironmentId.empty() ? defaults : mEnvironments.at(mEnvironmentId);
    }

    void Draw()
    {
        if (!mWarning.empty())
        {
            ImGui::TextWrapped("%s", mWarning.c_str());
        }
        if (ImGui::BeginCombo(Label("Preview environment"), mEnvironmentId.empty() ? Tr("Default") : mEnvironmentId.c_str()))
        {
            if (ImGui::Selectable(Label("Default"), mEnvironmentId.empty()))
            {
                mEnvironmentId.clear();
            }
            ImGui::PushID("scenes");
            for (const auto& [id, rendering] : mEnvironments)
            {
                if (ImGui::Selectable(id.c_str(), id == mEnvironmentId))
                {
                    mEnvironmentId = id;
                }
            }
            ImGui::PopID();
            ImGui::EndCombo();
        }
    }

    void Scan(const DefinitionPaths& paths)
    {
        mWarning.clear();
        mEnvironments.clear();
        std::vector<std::string> scenes;
        try
        {
            scenes = toy::kit::SceneCatalog(paths).ids;
        }
        catch (const std::exception& error)
        {
            mWarning += std::string(error.what()) + "\n";
        }
        for (const auto& scene : scenes)
        {
            try
            {
                if (auto env = toy::kit::LoadSceneEnvironment(paths, scene))
                {
                    mEnvironments.emplace(scene, env->Settings().characterRendering);
                }
                for (const auto& preset : toy::kit::EnvironmentDocument::LoadPresets(paths, scene))
                {
                    mEnvironments.emplace(scene + " / " + preset.PresetID(), preset.Settings().characterRendering);
                }
            }
            catch (const std::exception& error)
            {
                mWarning += scene + " / " + error.what() + "\n";
            }
        }
        if (!mEnvironmentId.empty() && !mEnvironments.contains(mEnvironmentId))
        {
            mWarning += mEnvironmentId + " / " + Tr("Cannot load the preview environment. Using defaults.") + "\n";
            mEnvironmentId.clear();
        }
        if (!mInitialized && !mEnvironments.empty())
        {
            mEnvironmentId = mEnvironments.begin()->first;
        }
        mInitialized = true;
    }

private:
    std::map<std::string, toy::kit::CharacterRendering> mEnvironments;
    std::string mEnvironmentId;
    bool mInitialized{};
    std::string mWarning;
};

} // namespace toy::kit::gear
