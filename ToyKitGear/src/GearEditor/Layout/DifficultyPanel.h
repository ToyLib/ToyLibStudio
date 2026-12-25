#pragma once

#include "KitSpawn/SpawnDifficulty.h"
#include "KitStudio/GearPaths.h"
#include "GearUI/Text.h"
#include <imgui.h>

namespace toy::kit::gear {

// Layout.json とは別のプロジェクト共通文書。シーンの保存や Undo に含めない。
class DifficultyPanel
{
public:
    void Draw(const GearPaths& paths)
    {
        if (!ImGui::CollapsingHeader(Label("Enemy difficulty"))) return;
        ImGui::PushID("Difficulty.json");
        ImGui::TextWrapped("%s", Tr("Shared by all stages. Save separately and restart the scene."));
        const auto file = paths.Resolve(GearPaths::Root) / "Difficulty.json";
        if (file != mFile || ImGui::Button(Label("Reload")))
        {
            mFile = file;
            mDoc = {};
            mDirty = false;
            mError.clear();
            mId[0] = 0;
            try { mDoc = LoadSpawnDifficulty(file); }
            catch (const std::exception& e) { mError = e.what(); }
        }
        if (mDirty || mDoc.source || mError.empty())
        {
            Edit();
            ImGui::BeginDisabled(!mDirty);
            if (ImGui::Button(Label("Save difficulty")))
            {
                try
                {
                    SaveSpawnDifficulty(file, mDoc);
                    mDirty = false;
                    mError.clear();
                }
                catch (const std::exception& e) { mError = e.what(); }
            }
            ImGui::EndDisabled();
            if (mDirty) { ImGui::SameLine(); ImGui::TextUnformatted(Tr("Unsaved")); }
        }
        if (!mError.empty()) ImGui::TextWrapped("%s", mError.c_str());
        ImGui::PopID();
    }

private:
    void Edit()
    {
        auto& presets = mDoc.presets;
        auto& active = mDoc.active;
        if (!presets.empty())
        {
            if (ImGui::BeginCombo(Label("Active preset"), active.c_str()))
            {
                for (const auto& [id, preset] : presets)
                {
                    if (ImGui::Selectable(id.c_str(), id == active))
                    {
                        active = id;
                        mDirty = true;
                    }
                }
                ImGui::EndCombo();
            }
            auto& preset = presets.at(active);
            const double min = 0, max = 1;
            mDirty |= ImGui::SliderScalar(Label("Spawn point ratio"), ImGuiDataType_Double, &preset.spawnPointRatio,
                                          &min, &max, "%.3f", ImGuiSliderFlags_AlwaysClamp);
            if (preset.spawnPointRatio == 0)
                ImGui::TextWrapped("%s", Tr("No enemies will spawn. Check defeat objectives."));
            mDirty |= ImGui::DragFloat(Label("Respawn time scale"), &preset.respawnTimeScale, .01f, .001f, 100.f,
                                       "%.3f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(presets.size() == 1);
            if (ImGui::Button(Label("Delete preset")))
            {
                presets.erase(active);
                active = presets.begin()->first;
                mDirty = true;
            }
            ImGui::EndDisabled();
        }
        ImGui::InputText(Label("Preset ID"), mId, sizeof(mId));
        ImGui::BeginDisabled(!GearPaths::ValidId(mId) || std::string_view(mId) == "active" || presets.contains(mId));
        if (ImGui::Button(Label("Add preset")))
        {
            presets.emplace(mId, presets.empty() ? SpawnDifficulty{} : presets.at(active));
            active = mId;
            mId[0] = 0;
            mDirty = true;
        }
        ImGui::EndDisabled();
    }

    std::filesystem::path mFile;
    SpawnDifficultyDocument mDoc;
    std::string mError;
    char mId[64]{};
    bool mDirty = false;
};

} // namespace toy::kit::gear
