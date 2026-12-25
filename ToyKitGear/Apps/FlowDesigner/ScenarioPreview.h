#pragma once
#include "GearUI/Theme.h"
#include "Navigation.h"

namespace flow_designer {
struct ScenarioPreview
{
    Navigation& nav;
    using View = Navigation::View;

    Preview preview;
    bool fromSelection = false;
    bool resetScroll = false;

    // 会話のプレビューを進め、選択肢や台詞の切り替えを実際の流れに沿って確認する。
    void Draw()
    {
        if (ImGui::Button(Label("Preview")))
        {
            nav.Try([&] {
                preview.Start(nav.doc.data, nav.project.CurrentEvents(), fromSelection ? nav.Nodes()[nav.selected].id : "");
                resetScroll = true;
                ImGui::OpenPopup(Label("Dialogue Preview"));
            });
        }
        ImGui::SameLine();
        ImGui::Checkbox(Label("From node"), &fromSelection);
        const auto size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize({std::min(740.f, size.x*.9f), std::min(510.f, size.y*.9f)});
        if (!ImGui::BeginPopupModal(Label("Dialogue Preview"), nullptr, ImGuiWindowFlags_NoResize))
        {
            return;
        }
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s   /   %s", nav.doc.data.eventID.c_str(), preview.Node().c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", Tr("  Preview only"));
        ImGui::Separator();

        const float footer = ImGui::GetFrameHeightWithSpacing() * 1.4f;
        ImGui::BeginChild("Dialogue", {0, -footer});
        const bool enteringNode = resetScroll;
        if (resetScroll)
        {
            ImGui::SetScrollY(0);
            resetScroll = false;
        }
        if (preview.Finished())
        {
            ImGui::TextDisabled("%s", Tr("END"));
            if (preview.Event().empty())
            {
                ImGui::TextUnformatted(Tr("Conversation finished."));
            }
            else
            {
                ImGui::TextColored(toy::kit::gear::theme::Warning(), Tr("Event  /  %s"), preview.Event().c_str());
            }
        }
        else
        {
            const auto& line = preview.Line();
            ImGui::Spacing();
            ImGui::TextWrapped("%s", line.Message().c_str());
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            if (line.choices.empty())
            {
                if (ImGui::Button(Label("Next"), {140,0}) || ImGui::IsKeyPressed(ImGuiKey_Enter, false))
                {
                    preview.Advance();
                    resetScroll = true;
                }
            }
            else
            {
                for (size_t i = 0; i < line.choices.size(); ++i)
                {
                    ImGui::PushID(static_cast<int>(i));
                    const bool initial = static_cast<int>(i) == line.defaultChoice;
                    const auto label = std::to_string(i + 1) + ".  " + line.choices[i] + (initial ? Tr("  [Default]") : "");
                    const float wrap = std::max(1.f, ImGui::GetContentRegionAvail().x - 24);
                    const float height = ImGui::CalcTextSize(label.c_str(), nullptr, false, wrap).y + 16;
                    const auto pos = ImGui::GetCursorScreenPos();
                    if (enteringNode && initial)
                    {
                        ImGui::SetKeyboardFocusHere();
                    }
                    bool picked = ImGui::Button("##pick", {-1,height});
                    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                        {pos.x+12,pos.y+8}, ImGui::GetColorU32(ImGuiCol_Text), label.c_str(), nullptr, wrap);
                    ImGui::PopID();
                    if (picked)
                    {
                        preview.Advance(i);
                        resetScroll = true;
                        break;
                    }
                }
            }
        }
        ImGui::EndChild();
        ImGui::Separator();
        ImGui::BeginDisabled(!preview.CanBack());
        if (ImGui::Button(Label("Back")))
        {
            preview.Back();
            resetScroll = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Restart")))
        {
            preview.Restart();
            resetScroll = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Edit node")))
        {
            nav.Select(nav.doc.data.Find(preview.Node()));
            nav.Focus();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
};
} // namespace flow_designer
