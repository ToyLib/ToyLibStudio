#include "MenuEditor.h"
#include "GearUI/Text.h"
#include <imgui.h>
#include <algorithm>

namespace toy::kit::gear
{
void MenuEditor::Test()
{
    if (ImGui::Button(Label("End test")))
    {
        testing = false;
        return;
    }
    ImGui::SameLine();
    if (ImGui::Button(Label("Restart")))
    {
        try { StartTest(); }
        catch (const std::exception& e)
        {
            error = e.what();
            testing = false;
            return;
        }
    }
    ImGui::TextWrapped("%s", Tr("Up / Down: select   Enter: confirm   Backspace: back"));
    if (preview.Active())
    {
        const auto& page = preview.Current();
        ImGui::SeparatorText(page.id.c_str());
        const float width = std::min(page.width, ImGui::GetContentRegionAvail().x);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.045f, .075f, .14f, .96f));
        ImGui::BeginChild("preview", {width, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
        if (!page.title.empty())
        {
            ImGui::TextUnformatted(page.title.c_str());
        }
        const bool keys = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        bool decide = keys && ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        bool back = keys && ImGui::IsKeyPressed(ImGuiKey_Backspace, false);
        if (keys)
        {
            preview.Move(ImGui::IsKeyPressed(ImGuiKey_DownArrow) - ImGui::IsKeyPressed(ImGuiKey_UpArrow));
        }
        if (page.dynamic && !preview.asking)
        {
            Sample(page);
        }
        else if (preview.asking)
        {
            const auto question = page.dynamic
                ? page.dynamic->QuestionFor(std::string(Tr("Sample")) + " " + std::to_string(preview.Index()+1))
                : page.items.at(preview.Index()).question;
            ImGui::TextWrapped("%s", question.c_str());
            if (ImGui::Button(Label("Yes")))
            {
                decide = true;
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("No")))
            {
                back = true;
            }
        }
        else
        {
            for (int i = 0; i < int(page.items.size()); ++i)
            {
                ImGui::PushID(i);
                if (ImGui::Selectable(page.items[i].label.c_str(), preview.Index() == i, 0, {0, page.itemHeight}))
                {
                    preview.Index() = i;
                    decide = true;
                }
                ImGui::PopID();
            }
            if (page.allowCancel && ImGui::Button(Label("Back")))
            {
                back = true;
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        if (back)
        {
            preview.Back();
        }
        else if (decide)
        {
            preview.Decide();
        }
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Menu closed"));
    }
    ImGui::SeparatorText(Tr("Event log (preview only)"));
    for (const auto& entry : preview.events)
    {
        ImGui::TextUnformatted(entry.c_str());
    }
}

void MenuEditor::Sample(const MenuDesc& page)
{
    const auto& settings = *page.dynamic;
    if (settings.showStatus)
    {
        ImGui::TextUnformatted(Tr("Sample status 75 / 100"));
    }
    if (ImGui::SliderInt(Label("Sample rows"), &preview.sampleCount, 0, 32))
    {
        preview.Index() = 0;
    }
    if (!preview.sampleCount)
    {
        ImGui::TextWrapped("%s", settings.emptyText.empty() ? "—" : settings.emptyText.c_str());
    }
    const bool detail = settings.layout == MenuLayout::DetailList;
    const int rows = detail ? settings.visibleRows : preview.sampleCount;
    const int first = std::max(0, preview.Index() - rows + 1);
    for (int i = first; i < std::min(preview.sampleCount, first + rows); ++i)
    {
        std::string label = std::string(Tr("Sample")) + " " + std::to_string(i+1);
        if (settings.showValue)
        {
            label += "     × " + std::to_string(i+1);
        }
        if (ImGui::Selectable(label.c_str(), preview.Index() == i, 0, {0, page.itemHeight}))
        {
            preview.Index() = i;
        }
    }
    if (detail && preview.sampleCount)
    {
        ImGui::Separator();
        if (settings.showIcon)
        {
            const auto p = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled({p.x+20,p.y+20}, 18.f, IM_COL32(247,143,96,255));
            ImGui::Dummy({40,40});
            ImGui::SameLine();
        }
        if (settings.showDescription)
        {
            ImGui::TextWrapped("%s %d", Tr("Sample description"), preview.Index()+1);
        }
        ImGui::Checkbox(Label("Unavailable"), &preview.sampleDisabled);
        if (preview.sampleDisabled && settings.showDisabledReason)
        {
            ImGui::TextWrapped("%s", Tr("Sample unavailable reason"));
        }
        ImGui::BeginDisabled(preview.sampleDisabled);
        if (!settings.actionLabel.empty() && ImGui::Button(settings.actionLabel.c_str()))
        {
            preview.Decide();
        }
        ImGui::EndDisabled();
    }
    if (ImGui::Button(Label("Back")))
    {
        preview.Back();
    }
}
}
