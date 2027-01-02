#pragma once

#include "KitStudio/Settings/DirectorySettings.h"
#include "GearUI/Theme.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <filesystem>

namespace studio::config
{
inline bool DrawDirectoryTable(toy::kit::DirectorySettings& settings, const std::filesystem::path& root)
{
    namespace fs = std::filesystem;
    using toy::kit::gear::Label;
    using toy::kit::gear::Tr;
    bool changed{};
    const float footer = ImGui::GetFrameHeightWithSpacing() * 3;
    const auto height = std::max(100.f, ImGui::GetContentRegionAvail().y - footer);
    if (!ImGui::BeginTable("Folders", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                          ImGuiTableFlags_BordersInnerH, {0, height}))
    {
        return false;
    }
    const float unit = ImGui::GetFontSize();
    ImGui::TableSetupColumn(Label("Default name"), ImGuiTableColumnFlags_WidthFixed, unit * 11);
    ImGui::TableSetupColumn(Label("Path relative to KitGear"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(Label("State"), ImGuiTableColumnFlags_WidthFixed, unit * 6);
    ImGui::TableSetupColumn(Label("Operation"), ImGuiTableColumnFlags_WidthFixed, unit * 6);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();
    for (auto folder : toy::kit::DefinitionPaths::Folders)
    {
        ImGui::PushID(folder);
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(toy::kit::DefinitionPaths::DefaultDirectory(folder));
        ImGui::TableSetColumnIndex(1);
        auto value = settings.Value(folder);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##path", &value))
        {
            settings.Set(folder, value);
            changed = true;
        }
        ImGui::TableSetColumnIndex(2);
        const fs::path dir(std::u8string(value.begin(), value.end()));
        std::error_code ec;
        if (value.empty() || dir.has_root_path() || value.find_first_of("\\:") != std::string::npos ||
            std::find(dir.begin(), dir.end(), "..") != dir.end())
        {
            ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Check##Folder"));
        }
        else if (fs::is_directory(root / dir, ec))
        {
            ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", Tr("Exists"));
        }
        else
        {
            ImGui::TextColored(toy::kit::gear::theme::Warning(), "%s", Tr("Missing"));
        }
        ImGui::TableSetColumnIndex(3);
        ImGui::BeginDisabled(value == toy::kit::DefinitionPaths::DefaultDirectory(folder));
        if (ImGui::SmallButton(Label("Restore default")))
        {
            settings.Set(folder, toy::kit::DefinitionPaths::DefaultDirectory(folder));
            changed = true;
        }
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::EndTable();
    return changed;
}
}
