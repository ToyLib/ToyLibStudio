#pragma once
#include "GearUI/Theme.h"
#include "Navigation.h"

namespace flow_designer {
struct ProjectTree
{
    Navigation& nav;
    using View = Navigation::View;

    std::string scenarioID, createError, speaker;
    void GameSelector()
    {
        ImGui::SetNextItemWidth(165);
        if (ImGui::BeginCombo("##game", Utf8(nav.project.game.filename()).c_str()))
        {
            for (auto& path : nav.games)
            {
                if (ImGui::Selectable(Utf8(path.filename()).c_str(), path == nav.project.game) && path != nav.project.game)
                {
                    nav.ChangeGame(path);
                }
            }
            ImGui::EndCombo();
        }
    }

    void Draw()
    {
        ImGui::TextDisabled("%s",Tr("Project"));
        ImGui::SameLine();
        if (ImGui::SmallButton(Label("Refresh")))
        {
            nav.Try([&] { nav.RefreshTree(); nav.entries = ReadScenarios(nav.project.Paths()).files; });
        }

        // 末端も同じ TreeNode で描き、各階層のラベルを一段ずつ下げる。
        ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,ImGui::GetTreeNodeToLabelSpacing());
        const auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                           ImGuiTreeNodeFlags_DrawLinesToNodes;
        const auto click = [] { return ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen(); };
        const auto game = Utf8(nav.project.game.filename());
        if (nav.revealBranch)
        {
            ImGui::SetNextItemOpen(true);
        }
        const bool expanded = ImGui::TreeNodeEx(game.c_str(),flags | ImGuiTreeNodeFlags_DefaultOpen |
            (nav.view == View::Flow ? ImGuiTreeNodeFlags_Selected : 0), "%s%s",game.c_str(),nav.FlowDirty() ? " *" : "");
        if (click())
        {
            nav.ShowFlow();
        }
        std::function<void()> visit;
        if (expanded)
        {
            const bool dirty = nav.doc.Dirty();
            for (const auto& scene : nav.phases.scenes)
            {
                const bool current = scene == nav.phases.draft.file.parent_path();
                const auto* data = nav.tree.Data(nav.phases,scene);
                const auto name = Utf8(scene.filename());
                if (current && nav.revealBranch && nav.view != View::Flow)
                {
                    ImGui::SetNextItemOpen(true);
                }
                const bool focused = nav.view == View::Flow && nav.flow.selected == name;
                if (focused)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text,toy::kit::gear::theme::Accent());
                }
                const bool open = ImGui::TreeNodeEx(name.c_str(),flags |
                    (current && nav.view == View::Scene ? ImGuiTreeNodeFlags_Selected : 0) |
                    (data ? 0 : ImGuiTreeNodeFlags_Leaf), "%s%s",name.c_str(),
                    data ? (current && nav.phases.draft.Dirty() ? " *" : "") : (nav.tree.errors.contains(scene) ? " !" : " +"));
                if (focused)
                {
                    ImGui::PopStyleColor();
                }
                if (click())
                {
                    visit = [this,scene] { nav.VisitScene(scene); };
                }
                if (!open)
                {
                    continue;
                }
                if (!data)
                {
                    if (nav.tree.errors.contains(scene))
                    {
                        ImGui::TextWrapped("%s",nav.tree.errors.at(scene).c_str());
                    }
                    ImGui::TreePop();
                    continue;
                }
                for (const auto& id : data->ProgressionOrder())
                {
                    const auto& phase = data->phases.at(id);
                    const auto& scenarios = phase.events;
                    const bool active = current && nav.phases.selected == id;
                    const auto& baseline = nav.phases.draft.baseline.phases;
                    const bool edited = current && (!baseline.contains(id) || baseline.at(id) != phase);
                    if (active && nav.revealBranch && nav.view != View::Flow)
                    {
                        ImGui::SetNextItemOpen(true);
                    }
                    if (active && nav.view == View::Scene)
                    {
                        ImGui::PushStyleColor(ImGuiCol_Text,toy::kit::gear::theme::Accent());
                    }
                    const bool show = ImGui::TreeNodeEx(id.c_str(),flags |
                        (active && nav.view == View::Phase ? ImGuiTreeNodeFlags_Selected : 0) |
                        (scenarios.empty() ? ImGuiTreeNodeFlags_Leaf : 0), "%s%s",id.c_str(),edited ? " *" : "");
                    if (active && nav.view == View::Scene)
                    {
                        ImGui::PopStyleColor();
                    }
                    if (click())
                    {
                        visit = [this,scene,id] { nav.VisitBranch(scene,id); };
                    }
                    if (!show)
                    {
                        continue;
                    }
                    for (const auto& trigger : scenarios)
                    {
                        if (trigger.scenario.empty())
                        {
                            continue;
                        }
                        const bool same = trigger.scenario == nav.doc.data.eventID;
                        const bool selectedTrigger = active && nav.fromPhase && nav.view == View::Scenario && same;
                        ImGui::TreeNodeEx(trigger.startDelay ? "##auto" : trigger.target.c_str(),flags | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet |
                            ImGuiTreeNodeFlags_NoTreePushOnOpen | (selectedTrigger ? ImGuiTreeNodeFlags_Selected : 0),
                            "%s%s%s",trigger.scenario.c_str(),trigger.startDelay ? Tr(" (auto)") : "",same && dirty ? " *" : "");
                        if (ImGui::IsItemClicked())
                        {
                            visit = [this,scene,id,key = trigger.scenario] { nav.VisitBranch(scene,id,key); };
                        }
                        if (ImGui::IsItemHovered())
                        {
                            ImGui::SetTooltip("%s / %s",trigger.startDelay ? Tr("Phase start") : trigger.target.c_str(),trigger.scenario.c_str());
                        }
                    }
                    ImGui::TreePop();
                }
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }
        ImGui::PopStyleVar();
        nav.revealBranch = false;
        if (visit)
        {
            visit();
        }
    }

    void Library()
    {
        ImGui::SeparatorText(Tr("Scenario library"));
        NewScenario(false);
        const char* scopes[] = {"Current phase","Current scene","All scenarios","No phase references"};
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##scope",Tr(scopes[static_cast<int>(nav.tree.scope)])))
        {
            for (int i = 0; i < 4; ++i)
            {
                ImGui::BeginDisabled(i < 2 && nav.phases.draft.file.empty());
                if (ImGui::Selectable(Tr(scopes[i]),nav.tree.scope == static_cast<ScenarioScope>(i)))
                {
                    nav.tree.scope = static_cast<ScenarioScope>(i);
                }
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        if (nav.tree.scope == ScenarioScope::Unreferenced && !nav.tree.errors.empty())
        {
            ImGui::TextWrapped("%s",Tr("Cannot check all phase files."));
        }
        const auto refs = nav.tree.References(nav.phases);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", Tr("Find scenario ID"), &nav.filter);
        const bool dirty = nav.doc.Dirty();
        bool found = false, listed = false;
        for (auto& entry : nav.entries)
        {
            const auto label = entry.id.empty() ? Utf8(entry.file.filename()) : entry.id;
            if (!nav.tree.Visible(entry.id,refs) || label.find(nav.filter) == std::string::npos)
            {
                continue;
            }
            found = true;
            ImGui::PushID(&entry);
            ImGui::BeginDisabled(!entry.error.empty());
            const bool current = entry.file == nav.doc.file;
            listed |= current && entry.error.empty();
            if (ImGui::Selectable((label + (current && dirty ? " *" : "")).c_str(), nav.view == View::Scenario && current))
            {
                if (nav.tree.scope == ScenarioScope::Phase)
                {
                    nav.VisitBranch(nav.phases.draft.file.parent_path(),nav.phases.selected,entry.id);
                }
                else
                {
                    nav.ConfirmReplace(entry.file != nav.doc.file && nav.doc.Dirty(), [this, path = entry.file] {
                        if (path != nav.doc.file)
                        {
                            nav.Open(path);
                        }
                        nav.fromPhase = false;
                        nav.view = View::Scenario;
                    });
                }
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            {
                ImGui::SetTooltip("%s", Utf8(entry.file).c_str());
            }
            if (!entry.error.empty())
            {
                ImGui::TextWrapped("%s", entry.error.c_str());
            }
            ImGui::PopID();
        }
        // フィルター外や新規の台本にも、未保存の間はいつでも戻れるようにする。
        if (dirty && !listed)
        {
            if (ImGui::Selectable((nav.doc.data.eventID + " *").c_str(),nav.view == View::Scenario))
            {
                if (nav.tree.scope == ScenarioScope::Phase && refs.contains(nav.doc.data.eventID))
                {
                    nav.VisitBranch(nav.phases.draft.file.parent_path(),nav.phases.selected,nav.doc.data.eventID);
                }
                else
                {
                    nav.fromPhase = false;
                    nav.view = View::Scenario;
                    nav.status.clear();
                }
            }
        }
        else if (!found)
        {
            ImGui::TextWrapped("%s", Tr(nav.entries.empty() ? "No scenario JSON files found." : "No matching scenarios"));
        }
        if (nav.view != View::Scenario || nav.doc.file.empty())
        {
            return;
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("NODES"));
        for (int i = 0; i < static_cast<int>(nav.Nodes().size()); ++i)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(nav.Nodes()[i].id.c_str(), nav.selected == i))
            {
                nav.Select(i);
                nav.Focus();
            }
            ImGui::PopID();
        }
    }

    void NewScenario(bool linked)
    {
        const auto speakers = linked ? ScenarioTree::Speakers(nav.phases) : std::vector<std::string>{};
        ImGui::BeginDisabled(nav.project.game.empty());
        if (ImGui::Button(Label("New scenario")))
        {
            scenarioID.clear();
            speaker = speakers.empty() ? "" : speakers.front();
            createError.clear();
            ImGui::OpenPopup(Label("New scenario"));
        }
        ImGui::EndDisabled();
        ImGui::SetNextWindowSize({430, 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(Label("New scenario"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::TextDisabled("%s", Utf8(nav.scenarioDirectory.lexically_relative(nav.project.game.parent_path())).c_str());
        if (linked)
        {
            ImGui::Text("%s / %s",Utf8(nav.phases.draft.file.parent_path().filename()).c_str(),nav.phases.selected.c_str());
            if (speakers.empty())
            {
                ImGui::TextWrapped("%s",Tr("Show an interactive NPC without a scene slot first."));
            }
            else
            {
                PhaseEditor::Pick("NPC",speaker,speakers);
            }
            ImGui::TextWrapped("%s",Tr("Save the scenario first, then save the phase."));
        }
        ImGui::TextUnformatted(Tr("Scenario ID"));
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1);
        bool enter = ImGui::InputTextWithHint("##newID", "VillageTalk", &scenarioID, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::TextWrapped(Tr("Save writes %s.json after you enter the first line."), scenarioID.empty() ? "<ID>" : scenarioID.c_str());
        if (!createError.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text, toy::kit::gear::theme::Error());
            ImGui::TextWrapped("%s", createError.c_str());
            ImGui::PopStyleColor();
        }
        const bool ready = !linked || !speaker.empty();
        ImGui::BeginDisabled(!ready);
        const bool create = ImGui::Button(Label("Create"));
        ImGui::EndDisabled();
        if (ready && (create || enter))
        {
            try
            {
                nav.CreateScenario(scenarioID,linked ? speaker : std::string{});
                ImGui::CloseCurrentPopup();
            }
            catch (const std::exception& e)
            {
                createError = e.what();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void Breadcrumbs()
    {
        if (nav.view == View::Flow || nav.project.game.empty())
        {
            return;
        }
        ImGui::PushID("Navigation");
        auto crumb = [](const std::string& name) {
            const bool clicked = ImGui::SmallButton(name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("/");
            ImGui::SameLine();
            return clicked;
        };
        const bool game = crumb(Utf8(nav.project.game.filename()));
        const auto folder = nav.phases.draft.file.parent_path();
        bool scene = false, phase = false;
        if (nav.view == View::Scene)
        {
            ImGui::TextUnformatted(Utf8(folder.filename()).c_str());
        }
        else if (nav.view == View::Phase || nav.fromPhase)
        {
            ImGui::PushID("Scene");
            scene = crumb(Utf8(folder.filename()));
            ImGui::PopID();
            if (nav.view == View::Phase)
            {
                ImGui::TextUnformatted(nav.phases.selected.c_str());
            }
            else
            {
                phase = crumb(nav.phases.selected);
            }
        }
        else
        {
            ImGui::TextDisabled("%s /",Tr("Scenario library"));
            ImGui::SameLine();
        }
        if (nav.view == View::Scenario)
        {
            ImGui::TextUnformatted(nav.doc.data.eventID.c_str());
        }
        ImGui::PopID();
        if (game)
        {
            nav.ShowFlow();
        }
        if (scene)
        {
            nav.VisitScene(folder);
        }
        if (phase)
        {
            nav.VisitBranch(folder,nav.phases.selected);
        }
    }
};
} // namespace flow_designer
