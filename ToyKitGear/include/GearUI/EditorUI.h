#pragma once

#include "GearUI/Theme.h"
#include <imgui.h>
#include <algorithm>

namespace toy::kit::gear::editor {

// ファイル操作は New → Save → Save As → Reload/Refresh → Reset の順に並べる。
enum class Action { First, Next, FirstSave, NextSave };

// First は行の先頭、Next は直前のボタンの右に配置する。Save 付きの指定では保存操作を強調する。
inline bool FileButton(const char* label, Action action = Action::Next, float fixedWidth = 0)
{
    const auto& style = ImGui::GetStyle();
    const float width = fixedWidth > 0 ? fixedWidth : std::max(4.f * ImGui::GetFontSize(),
        ImGui::CalcTextSize(label, nullptr, true).x + 2 * style.FramePadding.x);
    if (action == Action::Next || action == Action::NextSave)
    {
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + width <= right)
        {
            ImGui::SameLine();
        }
    }
    const bool primary = action == Action::FirstSave || action == Action::NextSave;
    if (primary)
    {
        ImGui::PushStyleColor(ImGuiCol_Button, theme::IsLight() ? ImVec4(.55f,.83f,.81f,1) : ImVec4(.07f, .38f, .40f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::IsLight() ? ImVec4(.65f,.89f,.86f,1) : ImVec4(.09f, .47f, .49f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::IsLight() ? ImVec4(.45f,.75f,.72f,1) : ImVec4(.05f, .31f, .33f, 1));
    }
    const bool clicked = ImGui::Button(label, {width, 0});
    if (primary)
    {
        ImGui::PopStyleColor(3);
    }
    return clicked;
}

// 削除や取り消せない操作のボタン。通常の操作と色で区別する。
inline bool DangerButton(const char* label, const ImVec2& size = {0, 0}, bool small = false)
{
    ImGui::PushStyleColor(ImGuiCol_Button, theme::IsLight() ? ImVec4(1,.80f,.80f,1) : ImVec4(.38f, .15f, .16f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, theme::IsLight() ? ImVec4(1,.72f,.72f,1) : ImVec4(.52f, .19f, .20f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, theme::IsLight() ? ImVec4(.95f,.64f,.64f,1) : ImVec4(.30f, .11f, .12f, 1));
    const bool clicked = small ? ImGui::SmallButton(label) : ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

} // namespace toy::kit::gear::editor
