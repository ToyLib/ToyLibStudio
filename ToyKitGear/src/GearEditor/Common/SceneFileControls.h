#pragma once
#include "KitCore/Project/DefinitionPaths.h"

#include "SceneFileBar.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
#include "KitScene/IScene.h"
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
//  配置・環境・オーディオの別名保存で、シーン ID の検証と保存先の表示を共通化する。
//  保存処理は呼び出し側から受け取り、成功したときだけダイアログを閉じる。
//=============================================================================
class SceneFileControls
{
public:
    explicit SceneFileControls(const DefinitionPaths& mounted) : paths(mounted) {}

    // 別名保存では元のシーン ID と編集中の配置を変更しない。
    // save には決定した保存先を渡す。失敗時は false を返すと、同じダイアログで再入力できる。
    void SaveAs(SceneFileBar::Action action, DefinitionPaths::SceneFile kind, std::string& status, const auto& save)
    {
        if (action == SceneFileBar::Action::SaveAs)
        {
            saveID.clear();
            saveFailed = false;
            ImGui::OpenPopup(Label("Save As"));
        }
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
        const auto file = DefinitionPaths::ScenePath(saveID, kind).generic_string();
        const auto destination = paths.SceneDestination(file, kind);
        const bool unavailable = destination.empty();
        if (unavailable)
        {
            ImGui::TextDisabled("%s", Tr("Start with A-Z or a-z. Use letters, digits and _."));
        }
        else
        {
            ImGui::Text("%s", destination.string().c_str());
        }
        ImGui::BeginDisabled(unavailable);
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

    void DrawEnvironment(IScene& scene)
    {
        auto& environment = scene.Editing().Environment();
        if (lastPreset != environment.Document().PresetID())
        {
            environmentStatus.clear();
            lastPreset = environment.Document().PresetID();
        }
        const auto file = DefinitionPaths::EnvironmentPreset(scene.GetSceneID(), "Default").generic_string();
        const auto destination = paths.SceneDestination(file, DefinitionPaths::SceneFile::Environment);
        const bool available = !destination.empty();
        const bool saved = !environment.Document().Path().empty();
        const auto action = SceneFileBar{environment.HasUnsavedChanges(), saved || available, saved}.Draw();
        if (action == SceneFileBar::Action::Save)
        {
            const bool ok = saved ? environment.Save() : environment.SaveAs(file);
            environmentStatus = ok ? Tr("Saved") : Tr("Save failed. Check file and values.");
        }
        SaveAs(action, toy::kit::DefinitionPaths::SceneFile::Environment, environmentStatus, [&](const std::string& path) {
            return environment.SaveAs(path, !saved && (!available || file == path));
        });
        if (action == SceneFileBar::Action::Reload)
        {
            environmentStatus = scene.ReloadDefinitions(SceneReloadScope::CurrentEnvironment) ? Tr("Reloaded") : Tr("Reload failed.");
        }
        if (action == SceneFileBar::Action::Revert)
        {
            environment.Reset();
            environmentStatus = saved ? Tr("Restored last saved settings") : Tr("Restored initial settings");
        }
        const auto target = environment.Document().Path().empty() && available ? destination.string() : environment.Document().Path();
        SceneFileBar::Status(target, environment.HasUnsavedChanges(), environmentStatus);
    }

private:
    const DefinitionPaths& paths;
    std::string saveID;
    bool saveFailed{};
    std::string environmentStatus, lastPreset;
};

} // namespace toy::kit::gear
