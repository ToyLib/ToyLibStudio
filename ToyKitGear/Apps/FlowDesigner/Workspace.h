#pragma once
#include "GearUI/Theme.h"
#include "GearEditor/PhaseMonitor.h"
#include "ProjectTree.h"
#include "PhaseStateTable.h"
#include "ScenarioEditor.h"

namespace flow_designer {
struct Workspace : Navigation
{
    using Navigation::Navigation;
    ProjectTree browser{*this};
    ScenarioEditor scenarioEditor{*this};
    std::function<void()> playPhase;
    void FollowLive(const toy::kit::gear::PhaseJump& jump)
    {
        using Target = toy::kit::gear::PhaseJump::Target;
        using Paths = toy::kit::DefinitionPaths;
        showHistory = false;
        if (jump.target == Target::Scenario || jump.target == Target::ScenarioRoute)
        {
            if (jump.scenario)
            {
                FollowScenario(*jump.scenario, jump.target == Target::ScenarioRoute);
            }
            return;
        }
        if (jump.target != Target::Transition)
        {
            eventPanel.FocusDefinition(jump.name, jump.target == Target::Progress);
            return;
        }
        Try([&]
        {
            if (!Paths::ValidId(jump.scene))
            {
                throw std::runtime_error(Tr("Check the scene ID."));
            }
            const auto file = project.Paths().Source(Paths::ScenePath(jump.scene, Paths::SceneFile::Phases));
            FollowPhase(file, jump.name, jump.index, [jump](const auto& draft)
            {
                const auto& data = draft.data.phases;
                const auto it = data.find(jump.name);
                if (it == data.end() || jump.index < 0 ||
                    static_cast<size_t>(jump.index) >= it->second.transitions.size() ||
                    it->second.transitions[jump.index] != jump.route)
                {
                    throw std::runtime_error(Tr("No transition matches this history entry. ") + jump.scene + " / " + jump.name);
                }
            });
        });
    }

    toy::kit::gear::PhaseMonitor monitor;
    std::shared_ptr<toy::kit::PhaseHistory> history;
    fs::path historyProject;
    bool showHistory{};

    void PhaseToolbar()
    {
        if (phases.draft.file.empty())
        {
            return;
        }
        if (ImGui::Button(Label("Reload")))
        {
            ConfirmReplace(phases.draft.Dirty(), [this] {
                const auto id = phases.selected;
                phases.Open(project.Paths(), phases.draft.file.parent_path());
                if (phases.Phases().contains(id))
                {
                    phases.Select(id);
                }
                else
                {
                    VisitScene(phases.draft.file.parent_path());
                }
                tree.Refresh(phases, project.Paths());
            });
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Save")) || SaveShortcut())
        {
            Try([&] {
                phases.draft.Save(project.Paths(), project.CurrentEvents());
                tree.Refresh(phases, project.Paths());
                status = Tr("Saved  ") + Utf8(phases.draft.file);
            });
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Check cutscene references")))
        {
            Try([this]()
            {
                phases.draft.ValidateDirection(project.Paths());
                status = Tr("Cutscene references valid");
            });
        }
        ImGui::SameLine();
        if (view == View::Phase)
        {
            browser.NewScenario(true);
            return;
        }
        if (ImGui::RadioButton(Label("Graph"),!phases.matrix))
        {
            phases.matrix = false;
        }
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Spawn matrix"),phases.matrix))
        {
            phases.matrix = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("+ Phase")))
        {
            phases.Add();
            phases.matrix = false;
            tree.scope = ScenarioScope::Scene;
            revealBranch = true;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Phases.json%s",phases.draft.Dirty() ? "  *" : "");
    }

    void DrawDocument()
    {
        if (view == View::Scenario)
        {
            scenarioEditor.Toolbar();
        }
        else
        {
            PhaseToolbar();
        }
        if (status.empty() && !(view == View::Scene && phases.matrix))
        {
            const char* hint = view == View::Scene ? "Select a phase to edit transitions. Double-click for spawn states and scenario triggers."
                : view == View::Phase ? "Edit weather, time, BGM, spawn states and scenario triggers for this phase."
                : "Drag a dot to connect  /  Drag background to pan  /  Wheel to zoom";
            ImGui::TextDisabled("%s",Tr(hint));
        }
        else if (!status.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text,error ? toy::kit::gear::theme::Error() : toy::kit::gear::theme::Accent());
            ImGui::TextWrapped("%s",status.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        const float available = ImGui::GetContentRegionAvail().x;
        const float right = std::min(375.f, available * .34f);
        if (view == View::Scene && phases.matrix && !phases.draft.file.empty())
        {
            ImGui::BeginChild("MatrixPanel",{0,0},true);
            PhaseStateTable{phases.draft}.Matrix();
            ImGui::EndChild();
        }
        else if (view == View::Scene && !phases.draft.file.empty())
        {
            ImGui::BeginChild("PhaseGraph",{-right-ImGui::GetStyle().ItemSpacing.x,0},true,ImGuiWindowFlags_HorizontalScrollbar);
            const auto previous = phases.selected;
            const bool openDetails = phases.Graph();
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("PhaseTransitions",{0,0},true);
            ImGui::TextColored(toy::kit::gear::theme::Accent(),"%s",phases.selected.c_str());
            phases.Transitions(eventPanel.Registry(), project.Paths());
            ImGui::EndChild();
            if (previous != phases.selected)
            {
                revealBranch = true;
            }
            if (openDetails)
            {
                VisitBranch(phases.draft.file.parent_path(),phases.selected);
            }
        }
        else if (view == View::Phase)
        {
            ImGui::BeginChild("PhaseSpawns",{available*.46f,0},true);
            ImGui::PushID(phases.selected.c_str());
            phases.PhaseEnvironment(project.Paths());
            ImGui::PopID();
            ImGui::SeparatorText(Tr("Spawn states"));
            PhaseStateTable{phases.draft}.States({phases.selected}, false);
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("PhaseTriggers",{0,0},true);
            phases.ScenarioTriggers(entries);
            ImGui::EndChild();
            if (!phases.openEvent.empty())
            {
                const auto id = std::exchange(phases.openEvent,{});
                VisitBranch(phases.draft.file.parent_path(),phases.selected,id);
            }
        }
        else if (view == View::Scenario && !doc.file.empty())
        {
            ImGui::BeginChild("Canvas",{-right-ImGui::GetStyle().ItemSpacing.x,0},false,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            const bool focusNode = centerScenario && focusRoute < 0;
            scenarioEditor.canvas.Draw();
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("Inspector",{0,0},true);
            if (focusNode)
            {
                ImGui::SetScrollY(0.f);
            }
            scenarioEditor.inspector.Draw();
            ImGui::EndChild();
        }
    }

    void Draw()
    {
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Game Flow Designer", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        browser.GameSelector();
        ImGui::SameLine();
        eventPanel.Draw(project);
        if (playPhase && (view == View::Scene || view == View::Phase || (view == View::Scenario && fromPhase)) &&
            !phases.selected.empty() && !phases.draft.file.empty())
        {
            ImGui::SameLine();
            if (ImGui::Button(Label("Play from phase")))
            {
                Try(playPhase);
            }
            if (ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", Tr("During playback, check events and progress conditions in Phase Designer Live (Shift + F10 to show or hide)."));
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s / %s", Utf8(phases.draft.file.parent_path().filename()).c_str(),
                                phases.selected.c_str());
        }
        if (history && historyProject == project.game)
        {
            ImGui::SameLine();
            if (ImGui::Button(Label("Last run history")))
            {
                showHistory = true;
            }
            if (showHistory)
            {
                const auto size = ImGui::GetIO().DisplaySize;
                ImGui::SetNextWindowSize({size.x * .88f, size.y * .8f}, ImGuiCond_FirstUseEver);
                if (ImGui::Begin(Label("Phase Designer / Last run history"), &showHistory))
                {
                    monitor.Draw(*history, eventPanel.Registry());
                }
                ImGui::End();
            }
        }
        if (auto jump = monitor.TakeJump())
        {
            FollowLive(*jump);
        }
        if (auto ref = eventPanel.TakeJump())
        {
            FollowReference(*ref);
        }
        ImGui::Separator();
        ImGui::BeginChild("ProjectTree",{std::clamp(ImGui::GetContentRegionAvail().x*.22f,215.f,345.f),0},true);
        if (!project.game.empty())
        {
            browser.Draw();
            browser.Library();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Editor");
        browser.Breadcrumbs();
        if (view == View::Flow)
        {
            ImGui::PushID("Flow");
            const auto previous = flow.selected;
            if (!status.empty())
            {
                ImGui::TextWrapped("%s",status.c_str());
            }
            if (flowOpened)
            {
                flow.Draw();
            }
            if (flow.selected != previous)
            {
                revealBranch = true;
            }
            if (std::exchange(flow.reload, false))
            {
                ConfirmReplace(flow.Dirty(), [this] { flow.Open(); });
            }
            if (!flow.openScene.empty())
            {
                FollowScene();
            }
            ImGui::PopID();
        }
        else
        {
            DrawDocument();
        }
        ImGui::EndChild();
        if (pending)
        {
            ImGui::OpenPopup(Label("Unsaved changes"));
        }
        if (ImGui::BeginPopupModal(Label("Unsaved changes"),nullptr,ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(Tr("Discard unsaved edits?"));
            if (ImGui::Button(Label("Discard")))
            {
                auto action = std::exchange(pending, {});
                Try(action);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                pending = {};
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::End();
    }
};

} // namespace flow_designer
