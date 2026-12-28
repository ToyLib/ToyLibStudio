#pragma once

#include <imgui.h>

namespace toy::kit::gear::theme {

// Read from the active context so launcher and editor windows can coexist.
inline bool IsLight()
{
    return ImGui::GetCurrentContext() && ImGui::GetStyleColorVec4(ImGuiCol_WindowBg).x > .5f;
}

inline void ApplyLight(ImGuiStyle& style)
{
    ImGui::StyleColorsLight(&style);
    auto* c = style.Colors;
    const ImVec4 accent{.00f,.39f,.39f,1};
    const ImVec4 hover{.75f,.91f,.90f,1};
    const ImVec4 selected{.55f,.83f,.81f,1};
    c[ImGuiCol_Text] = {.08f,.15f,.20f,1};
    c[ImGuiCol_TextDisabled] = {.33f,.40f,.46f,1};
    c[ImGuiCol_WindowBg] = {.95f,.97f,.98f,1};
    c[ImGuiCol_PopupBg] = {1,1,1,1};
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = {.68f,.75f,.79f,1};
    c[ImGuiCol_FrameBg] = {1,1,1,1};
    c[ImGuiCol_Tab] = c[ImGuiCol_Button] = {.84f,.89f,.92f,1};
    c[ImGuiCol_Header] = c[ImGuiCol_TitleBgActive] = {.81f,.91f,.92f,1};
    c[ImGuiCol_FrameBgHovered] = c[ImGuiCol_ButtonHovered] = c[ImGuiCol_HeaderHovered] =
        c[ImGuiCol_TabHovered] = hover;
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderActive] = c[ImGuiCol_FrameBgActive] =
        c[ImGuiCol_TabSelected] = selected;
    c[ImGuiCol_CheckMark] = c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_SliderGrab] =
        c[ImGuiCol_SliderGrabActive] = c[ImGuiCol_NavCursor] = c[ImGuiCol_InputTextCursor] = accent;
    c[ImGuiCol_TextSelectedBg] = {.05f,.65f,.61f,.30f};
}

inline ImVec4 Accent() { return ImGui::GetStyleColorVec4(ImGuiCol_CheckMark); }
inline ImVec4 Info() { return IsLight() ? ImVec4(.10f,.32f,.61f,1) : ImVec4(.48f,.74f,1,1); }
inline ImVec4 Muted() { return ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled); }
inline ImVec4 Warning() { return IsLight() ? ImVec4(.52f,.28f,.01f,1) : ImVec4(1,.8f,.35f,1); }
inline ImVec4 Error() { return IsLight() ? ImVec4(.69f,.12f,.10f,1) : ImVec4(1,.55f,.4f,1); }
inline ImVec4 Primary() { return IsLight() ? ImVec4(.55f,.83f,.81f,1) : ImVec4(.09f,.42f,.44f,1); }

// Preserve the hue of preview guides when their labels sit on a pale panel.
inline ImVec4 GuideLabel(ImU32 color)
{
    auto c = ImGui::ColorConvertU32ToFloat4(color);
    if (IsLight())
    {
        c.x *= .45f;
        c.y *= .45f;
        c.z *= .45f;
    }
    return c;
}

struct GraphColors
{
    ImU32 canvas, grid, node, selected, border, text, detail, accent, blue, gold;
};

inline GraphColors Graph()
{
    if (IsLight())
    {
        return {IM_COL32(235,241,245,255), IM_COL32(178,196,208,255), IM_COL32_WHITE,
                IM_COL32(210,242,237,255), IM_COL32(94,122,144,255),
                ImGui::GetColorU32(ImGuiCol_Text), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                ImGui::GetColorU32(Accent()), ImGui::GetColorU32(Info()), ImGui::GetColorU32(Warning())};
    }
    return {IM_COL32(18,24,33,255), IM_COL32(54,67,82,255), IM_COL32(35,46,60,255),
            IM_COL32(29,75,75,255), IM_COL32(94,116,145,255), IM_COL32(234,241,251,255),
            IM_COL32(188,202,220,255), IM_COL32(103,226,192,255), IM_COL32(123,181,250,255),
            IM_COL32(255,199,112,255)};
}

} // namespace toy::kit::gear::theme
