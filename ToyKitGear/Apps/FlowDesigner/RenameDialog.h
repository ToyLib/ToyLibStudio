#pragma once
#include "GearUI/Text.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <exception>
#include <string>

namespace flow_designer {
// 入力中に選択先が変わらないよう、確定と取消を一つのモーダルにまとめる。
struct RenameDialog
{
    std::string value, error;

    template<class Apply>
    void Draw(const char* label, const std::string& current, Apply apply)
    {
        using toy::kit::gear::Label;
        ImGui::TextUnformatted(toy::kit::gear::Tr(label));
        ImGui::SameLine();
        ImGui::TextUnformatted(current.c_str());
        ImGui::SameLine();
        const auto title = Label("Rename");
        if (ImGui::Button(title))
        {
            value = current;
            error.clear();
            ImGui::OpenPopup(title);
        }
        if (!ImGui::BeginPopupModal(title,nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        const bool enter = ImGui::InputText(Label(label),&value,ImGuiInputTextFlags_EnterReturnsTrue);
        if (ImGui::Button(title) || enter)
        {
            try
            {
                apply(value);
                ImGui::CloseCurrentPopup();
            }
            catch (const std::exception& e)
            {
                error = e.what();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        if (!error.empty())
        {
            ImGui::TextWrapped("%s",error.c_str());
        }
        ImGui::EndPopup();
    }
};
}
