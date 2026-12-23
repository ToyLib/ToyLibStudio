#pragma once
#include "KitStudio/GearPaths.h"

#include "GearUI/EditorUI.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScene/SceneEnvironment.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <string>
#include <utility>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

//=============================================================================
// SceneFileControls
//  配置と環境の別名保存で、シーン ID の検証と保存先の表示を共通化する。
//  保存処理は呼び出し側から受け取り、成功したときだけダイアログを閉じる。
//=============================================================================
class SceneFileControls
{
public:
    explicit SceneFileControls(std::string root) : assetRoot(std::move(root)) {}

    // 別名保存では元のシーン ID と編集中の配置を変更しない。
    // save には決定した保存先を渡す。失敗時は false を返すと、同じダイアログで再入力できる。
    void SaveAs(const char* filename, std::string& status, const auto& save, editor::Action position = editor::Action::Next)
    {
        if (editor::FileButton(Label("Save As..."), position))
        {
            saveID.clear();
            saveFailed = false;
            ImGui::OpenPopup(Label("Save As"));
        }
        ImGui::SetItemTooltip(Tr("Creates %s in the folder of the given Scene ID."), filename);
        if (!ImGui::BeginPopupModal(Label("Save As"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::SetNextItemWidth(260);
        if (ImGui::InputText(Label("Scene ID"), &saveID))
        {
            saveFailed = false;
        }
        ImGui::SetItemTooltip("%s", Tr("Start with a letter; then letters, digits and underscores."));
        const auto directory = SceneDirectory(saveID, assetRoot);
        const auto file = directory + filename;
        if (directory.empty())
        {
            ImGui::TextDisabled("%s", Tr("Start with A-Z or a-z. Use letters, digits and _."));
        }
        else
        {
            ImGui::Text("%s", paths.Resolve(file).string().c_str());
        }
        ImGui::BeginDisabled(directory.empty());
        if (ImGui::Button(Label("Create")))
        {
            saveFailed = !save(file);
            if (!saveFailed)
            {
                status = Tr("Created ") + file;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")))
        {
            ImGui::CloseCurrentPopup();
        }
        if (saveFailed)
        {
            ImGui::TextUnformatted(Tr("Cannot create file. Check ID, values and permissions."));
        }
        ImGui::EndPopup();
    }

    void DrawEnvironment(const char* sceneID, SceneEnvironment& environment)
    {
        if (lastPreset != environment.PresetID())
        {
            environmentStatus.clear();
            lastPreset = environment.PresetID();
        }
        const auto dir = SceneDirectory(sceneID, assetRoot);
        const bool saved = !environment.Path().empty();
        const auto file = dir + "Environment.json";
        if (saved || !dir.empty())
        {
            if (editor::FileButton(Label("Save"), editor::Action::FirstSave))
            {
                const bool ok = saved ? environment.Save() : environment.SaveAs(file);
                environmentStatus = ok ? Tr("Saved") : Tr("Save failed. Check file and values.");
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip(Tr("Saves only the environment settings.\n%s"), saved ? environment.Path().c_str() : file.c_str());
            }
        }
        SaveAs("Environment.json", environmentStatus, [&](const std::string& path) {
            return environment.SaveAs(path, !saved && (dir.empty() || file == path));
        }, saved || !dir.empty() ? editor::Action::Next : editor::Action::First);
        if (saved)
        {
            if (editor::FileButton(Label("Reload")))
            {
                environmentStatus = environment.Reload() ? Tr("Reloaded") : Tr("Reload failed.");
            }
            ImGui::SetItemTooltip("%s", Tr("Discards unsaved environment settings and reloads the saved file."));
        }
        if (editor::FileButton(Label("Revert")))
        {
            environment.Reset();
            environmentStatus = saved ? Tr("Restored last saved settings") : Tr("Restored initial settings");
        }
        ImGui::SetItemTooltip("%s", Tr("Restores the last saved environment settings, or the initial values if never saved."));
        if (!environmentStatus.empty())
        {
            ImGui::TextWrapped("%s", environmentStatus.c_str());
        }
        else if (!saved && !dir.empty())
        {
            ImGui::TextDisabled("%s", paths.Resolve(file).string().c_str());
        }
    }

private:
    const std::string assetRoot;
    const GearPaths paths{assetRoot};
    std::string saveID;
    bool saveFailed { false };
    std::string environmentStatus, lastPreset;
};

} // namespace toy::kit::gear
