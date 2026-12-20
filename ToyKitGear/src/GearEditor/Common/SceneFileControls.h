#pragma once
#include "KitStudio/StudioPaths.h"

#include "GearUI/EditorUI.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScene/SceneEnvironment.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <string>
#include <utility>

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
        if (editor::FileButton("Save As...", position))
        {
            saveID.clear();
            saveFailed = false;
            ImGui::OpenPopup("Save As");
        }
        ImGui::SetItemTooltip("指定した Scene ID のフォルダに %s を新規作成します。", filename);
        if (!ImGui::BeginPopupModal("Save As", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::SetNextItemWidth(260);
        if (ImGui::InputText("Scene ID", &saveID))
        {
            saveFailed = false;
        }
        ImGui::SetItemTooltip("先頭は英字、続きには英数字とアンダースコアが使えます。");
        const auto directory = SceneDirectory(saveID, assetRoot);
        const auto file = directory + filename;
        if (directory.empty())
        {
            ImGui::TextDisabled("Start with A-Z or a-z. Use letters, digits and _.");
        }
        else
        {
            ImGui::Text("%s", paths.Resolve(file).string().c_str());
        }
        ImGui::BeginDisabled(directory.empty());
        if (ImGui::Button("Create"))
        {
            saveFailed = !save(file);
            if (!saveFailed)
            {
                status = "Created " + file;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            ImGui::CloseCurrentPopup();
        }
        if (saveFailed)
        {
            ImGui::TextUnformatted("Cannot create file. Check ID, values and permissions.");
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
            if (editor::FileButton("Save", editor::Action::FirstSave))
            {
                const bool ok = saved ? environment.Save() : environment.SaveAs(file);
                environmentStatus = ok ? "Saved" : "Save failed. Check file and values.";
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("環境設定だけを保存します。\n%s", saved ? environment.Path().c_str() : file.c_str());
            }
        }
        SaveAs("Environment.json", environmentStatus, [&](const std::string& path) {
            return environment.SaveAs(path, !saved && (dir.empty() || file == path));
        }, saved || !dir.empty() ? editor::Action::Next : editor::Action::First);
        if (saved)
        {
            if (editor::FileButton("Reload"))
            {
                environmentStatus = environment.Reload() ? "Reloaded" : "Reload failed.";
            }
            ImGui::SetItemTooltip("未保存の環境設定を破棄し、保存ファイルから読み直します。");
        }
        if (editor::FileButton("Revert"))
        {
            environment.Reset();
            environmentStatus = saved ? "Restored last saved settings" : "Restored initial settings";
        }
        ImGui::SetItemTooltip("環境設定を最後に保存した状態に戻します。未保存の場合は初期値に戻します。");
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
    const StudioPaths paths{assetRoot};
    std::string saveID;
    bool saveFailed { false };
    std::string environmentStatus, lastPreset;
};

} // namespace toy::kit::gear
