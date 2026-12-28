#pragma once
#include "GearUI/Theme.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"
#include <string>

namespace toy::kit::gear {

// Keep all four positions even if a tab cannot perform an action.
struct SceneFileBar
{
    enum class Action { None, Save, SaveAs, Reload, Revert };
    bool dirty;
    bool canSave;
    bool canReload;
    bool canSaveAs{true};
    bool restart{};
    const char* reason{};

    Action Draw() const
    {
        Action result = Action::None;
        const char* names[] = {restart ? "Save and restart" : "Save", "Save As...", "Reload", "Discard changes"};
        const bool enabled[] = {canSave, canSaveAs, canReload, dirty};
        const Action actions[] = {Action::Save, Action::SaveAs, Action::Reload, Action::Revert};
        const auto& style = ImGui::GetStyle();
        const float available = ImGui::GetContentRegionAvail().x;
        const float spacing = style.ItemSpacing.x;
        const float padding = style.FramePadding.x * 2;
        float widths[4];
        float total = 3 * spacing;
        for (int i = 0; i < 4; ++i)
        {
            widths[i] = std::max(4.f * ImGui::GetFontSize(),
                ImGui::CalcTextSize(Tr(i == 0 ? "Save and restart" : names[i])).x + padding);
            total += widths[i];
        }
        const bool compact = total > available;
        const float half = std::max(1.f, (available - spacing) * .5f);
        for (int i = 0; i < 4; ++i)
        {
            if (i && (!compact || i % 2))
            {
                ImGui::SameLine();
            }
            ImGui::BeginDisabled(!enabled[i]);
            const auto position = i == 0 ? editor::Action::FirstSave : editor::Action::First;
            if (editor::FileButton(Label(names[i]), position, compact ? half : widths[i]))
            {
                if (dirty && (actions[i] == Action::Reload || actions[i] == Action::Revert))
                {
                    ImGui::OpenPopup(Label(names[i]));
                }
                else
                {
                    result = actions[i];
                }
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
            {
                const char* help[] = {
                    restart ? "Stage and Layout are saved together. The scene restarts." : "Save the current tab.",
                    canSaveAs ? "Create a copy for another scene." : "Use Assign HUD to select a different HUD.",
                    restart ? "Discards unsaved changes and reloads the scene from file." : "Read the file from disk.",
                    "Restore the last saved or initial values without reading the file."
                };
                ImGui::SetTooltip("%s", !enabled[i] && reason && (i == 0 || i == 2) ? reason : Tr(help[i]));
            }
        }
        for (int i : {2, 3})
        {
            if (!ImGui::BeginPopupModal(Label(names[i]), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            {
                continue;
            }
            ImGui::TextUnformatted(Tr(restart ? "Discard unsaved Stage and Layout changes?" : "Discard unsaved edits?"));
            if (ImGui::Button(Label(names[i])))
            {
                result = actions[i];
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        return result;
    }

    static void Status(const std::string& path, bool modified, const std::string& message, bool failed = false)
    {
        if (modified)
        {
            ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Unsaved changes"));
            ImGui::SameLine();
        }
        // Keep the filename visible even when the absolute path is wider than the panel.
        std::string shown = path.empty() ? Tr("Current scene (unsaved)") : path;
        const auto available = ImGui::GetContentRegionAvail().x;
        size_t start = 0;
        while (ImGui::CalcTextSize(shown.c_str()).x > available)
        {
            const auto slash = path.find_first_of("/\\", start);
            if (slash == std::string::npos)
            {
                break;
            }
            start = slash + 1;
            shown = ".../" + path.substr(start);
        }
        ImGui::TextDisabled("%s", shown.c_str());
        if (!path.empty() && ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", path.c_str());
        }
        if (!message.empty())
        {
            ImGui::TextColored(failed ? toy::kit::gear::theme::Error() : ImGui::GetStyleColorVec4(ImGuiCol_Text),
                               "%s", message.c_str());
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", message.c_str());
            }
        }
        ImGui::Separator();
    }
};
} // namespace toy::kit::gear
