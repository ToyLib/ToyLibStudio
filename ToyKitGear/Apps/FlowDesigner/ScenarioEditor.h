#pragma once
#include "ScenarioCanvas.h"
#include "ScenarioInspector.h"
#include "ScenarioPreview.h"

namespace flow_designer {
struct ScenarioEditor
{
    Navigation& nav;
    using View = Navigation::View;

    ScenarioCanvas canvas{nav};
    ScenarioInspector inspector{nav};
    ScenarioPreview preview{nav};

    void Toolbar()
    {
        if (ImGui::Button(Label("Reload")) && !nav.project.game.empty())
        {
            nav.ConfirmReplace(nav.doc.Dirty(), [this] { nav.ReloadScenario(); });
        }
        if (!nav.doc.file.empty())
        {
            ImGui::SameLine();
            if (ImGui::Button(Label("Save")) || SaveShortcut())
            {
                nav.Save();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("+ Node")))
            {
                auto p = nav.positions[nav.selected];
                p.x += 326;
                for (int i = 0; i < static_cast<int>(nav.positions.size()); ++i)
                {
                    if (std::abs(nav.positions[i].x - p.x) < 300)
                    {
                        p.y = std::max(p.y, nav.positions[i].y + nav.Height(i) + 42);
                    }
                }
                nav.Select(nav.doc.data.Add());
                nav.positions.push_back(p);
                nav.StorePositions();
                nav.Focus();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Arrange")))
            {
                nav.Arrange();
                for (auto& node : nav.Nodes())
                {
                    node.editorPos.reset();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Focus")))
            {
                nav.Focus();
            }
            ImGui::SameLine();
            preview.Draw();
            ImGui::SameLine();
            ImGui::Text("%s%s",nav.doc.data.eventID.c_str(),nav.doc.Dirty() ? "  *" : "");
        }
    }
};
} // namespace flow_designer
