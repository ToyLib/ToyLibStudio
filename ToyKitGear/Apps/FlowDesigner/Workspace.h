#pragma once
#include "FlowEditor.h"
#include "Document.h"
#include "ScenarioTree.h"
#include "../Common/EventPanel.h"
#include "Common/Project.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

namespace flow_designer {
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

using studio::Utf8;

inline std::string Destination(const toy::kit::ScenarioRoute& route)
{
    if (!route.next.empty())
    {
        return " > " + route.next;
    }
    if (route.emission)
    {
        return " ! " + route.emission->event;
    }
    return Tr(" / End");
}

struct Workspace
{
    std::vector<fs::path> games = studio::FindGames();
    studio::Project project;
    fs::path scenarioDirectory;
    std::vector<Entry> entries;
    toy::kit::ScenarioFile doc;
    PhaseEditor phases;
    ScenarioTree tree;
    bool revealBranch = false;
    toy::kit::gear::EventPanel eventPanel;
    FlowEditor flow{project, eventPanel};
    enum class View { Flow, Scene, Phase, Scenario };
    View view = View::Scenario;
    bool flowOpened = false;
    bool fromPhase = false;

    bool FlowDirty() const { return flowOpened && flow.Dirty(); }

    void EnsureFlow()
    {
        if (!flowOpened && !project.game.empty())
        {
            flow.Open();
            flowOpened = true;
        }
    }

    void ShowFlow()
    {
        const bool firstOpen = !flowOpened;
        EnsureFlow();
        if (firstOpen && !phases.draft.file.empty()) SyncScene(phases.draft.file.parent_path());
        tree.scope = ScenarioScope::All;
        fromPhase = false;
        view = View::Flow;
        status.clear();
    }

    CameraOptions cameras;
    EnvironmentOptions environments;
    std::string status, filter;
    RenameDialog renameNode;
    bool error = false;
    int selected = 0, focusRoute = -1;
    std::vector<ImVec2> positions;
    ImVec2 pan{24, 24};
    float zoom = 1;
    std::function<void()> pending;

    Workspace(const Workspace&) = delete;
    Workspace& operator=(const Workspace&) = delete;

    Workspace(const fs::path& game, const fs::path& logical)
    {
        eventPanel.navigation = true;
        Try([&] {
            if (!game.empty())
            {
                Switch(game, studio::Project{game}.Paths().Resolve(logical));
                return;
            }
            if (games.empty()) throw std::runtime_error("No KitGear projects found.");
            const bool scenario = logical == "KitGear/Scenarios";
            auto it = std::find_if(games.begin(), games.end(), [scenario](const auto& path) {
                return scenario ? fs::is_directory(studio::Project{path}.Scenarios())
                                : fs::exists(path / "KitGear/GameFlow.json");
            });
            Switch(it == games.end() ? games.front() : *it);
            if (!scenario) ShowFlow();
        });
    }

    void Try(const std::function<void()>& action)
    {
        status.clear();
        error = false;
        try
        {
            action();
        }
        catch (const std::exception& e)
        {
            error = true;
            status = e.what();
        }
    }

    void ConfirmReplace(bool dirty, std::function<void()> action)
    {
        if (dirty)
        {
            pending = std::move(action);
        }
        else
        {
            Try(action);
        }
    }

    auto& Nodes() { return doc.data.nodes; }

    void Select(int index)
    {
        selected = index;
    }

    float Height(int index)
    {
        auto& node = Nodes()[index];
        return 98.f + 26.f * (!node.choices.empty() ? node.choices.size() : 1);
    }

    void Arrange()
    {
        positions.assign(Nodes().size(), {-1, -1});
        std::vector<int> level{doc.data.Find(doc.data.start)};
        std::vector<bool> seen(Nodes().size());
        seen[level.front()] = true;
        float y = 0;
        while (!level.empty())
        {
            std::vector<int> next;
            float x = 0, height = 0;
            for (int i : level)
            {
                positions[i] = {x, y};
                x += 326;
                height = std::max(height, Height(i));
                auto enqueue = [&](toy::kit::ScenarioRoute& route) {
                    if (route.next.empty())
                    {
                        return;
                    }
                    int target = doc.data.Find(route.next);
                    if (target < 0 || seen[target])
                    {
                        return;
                    }
                    seen[target] = true;
                    next.push_back(target);
                };
                auto& node = Nodes()[i];
                for (auto& route : node.routes) enqueue(route);
            }
            y += height + 42;
            level = std::move(next);
        }
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            if (!seen[i])
            {
                positions[i] = {0, y};
                y += Height(i) + 42;
            }
        }
        pan = {24, 24};
        zoom = 1;
    }

    void Open(const fs::path& path)
    {
        toy::kit::ScenarioFile next;
        next.Open(path);
        Load(std::move(next));
    }

    void Load(toy::kit::ScenarioFile next)
    {
        phases.draft.DiscardDraft();
        doc = std::move(next);
        fromPhase = false;
        Select(doc.data.Find(doc.data.start));
        Arrange();
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            auto& node = Nodes()[i];
            if (!node.editorPos)
            {
                continue;
            }
            const auto& pos = *node.editorPos;
            positions[i] = {pos[0], pos[1]};
        }
        Focus();
    }

    void Focus()
    {
        pan = {24 - positions[selected].x * zoom, 24 - positions[selected].y * zoom};
    }

    void Switch(fs::path path, fs::path prefer = {})
    {
        auto directory = studio::Project{path}.Scenarios();
        auto list = ScanScenarios(directory);
        auto nextCameras = CameraOptions::Scan(path);
        auto nextEnvironments = ScanEnvironments(path);
        cameras = std::move(nextCameras);
        environments = std::move(nextEnvironments);
        project = studio::Project{std::move(path)};
        scenarioDirectory = std::move(directory);
        entries = std::move(list);
        doc = {};
        phases = {};
        tree = {};
        RefreshTree();
        flowOpened = false;
        fromPhase = false;
        view = prefer.filename() == "Phases.json" && prefer.parent_path().parent_path() ==
            project.Paths().Directory(toy::kit::GearPaths::Scenes) ? View::Scene : View::Scenario;
        if (prefer == flow.File()) ShowFlow();
        if (view == View::Scene)
        {
            revealBranch = true;
            phases.Open(prefer.parent_path());
            tree.scope = ScenarioScope::Scene;
        }
        filter.clear();
        auto valid = std::find_if(entries.begin(), entries.end(), [](const auto& e) { return e.error.empty(); });
        for (auto& e : entries)
        {
            if (e.file == prefer)
            {
                if (!e.error.empty())
                {
                    throw std::runtime_error(e.error);
                }
                Open(e.file);
                return;
            }
        }
        if (valid != entries.end())
        {
            Open(valid->file);
        }
    }

    void Save()
    {
        Try([&] {
            const bool creating = !doc.source;
            doc.Save(project.CurrentEvents());
            if (creating)
            {
                phases.draft.newTalk.reset();
                entries = ScanScenarios(scenarioDirectory);
            }
            status = Tr("Saved  ") + Utf8(doc.file.filename());
        });
    }

    void ChangeGame(const fs::path& path)
    {
        ConfirmReplace(FlowDirty() || doc.Dirty() || phases.draft.Dirty(), [this, path] {
            Switch(path);
            ShowFlow();
        });
    }

    void GameSelector()
    {
        ImGui::SetNextItemWidth(165);
        if (ImGui::BeginCombo("##game", Utf8(project.game.filename()).c_str()))
        {
            for (auto& path : games)
            {
                if (ImGui::Selectable(Utf8(path.filename()).c_str(), path == project.game) && path != project.game)
                {
                    ChangeGame(path);
                }
            }
            ImGui::EndCombo();
        }
    }

    void RefreshTree()
    {
        phases.ScanScenes(project.game);
        tree.Refresh(phases);
    }

    // 別シーンの台本を直接開く場合も、両方の読込が成功してから下書きを置き換える。
    void VisitBranch(fs::path scene, std::string phaseID, std::string scenario = {})
    {
        const bool changeScene = scene / "Phases.json" != phases.draft.file;
        const bool changeDoc = !scenario.empty() && scenario != doc.data.eventID;
        ConfirmReplace((changeScene && phases.draft.Dirty()) || (changeDoc && doc.Dirty()),
                       [this, scene, phaseID, scenario, changeScene, changeDoc] {
            PhaseDraft next;
            if (changeScene) next.Open(scene);
            const auto& data = changeScene ? next.data : phases.draft.data;
            const auto& phase = data.phases.at(phaseID);
            if (!scenario.empty() && std::ranges::none_of(phase.events, [&](const auto& talk) {
                return talk.scenario == scenario;
            })) throw std::runtime_error(Tr("The file has changed. Open it again."));
            if (changeDoc)
            {
                auto it = std::ranges::find_if(entries, [&](const auto& e) {
                    return e.id == scenario && e.error.empty();
                });
                if (it == entries.end()) throw std::runtime_error(std::string(Tr("Missing scenario")) + "  " + scenario);
                toy::kit::ScenarioFile incoming;
                incoming.Open(it->file);
                if (incoming.data.eventID != scenario) throw std::runtime_error(Tr("The file has changed. Open it again."));
                Load(std::move(incoming));
            }
            if (changeScene) phases.draft = std::move(next);
            revealBranch = true;
            phases.Select(phaseID);
            phases.focus = true;
            phases.matrix = false;
            SyncScene(scene);
            fromPhase = !scenario.empty();
            view = fromPhase ? View::Scenario : View::Phase;
            tree.scope = ScenarioScope::Phase;
            filter.clear();
        });
    }

    void ProjectTree()
    {
        ImGui::TextDisabled("%s",Tr("Project"));
        ImGui::SameLine();
        if (ImGui::SmallButton(Label("Refresh")))
            Try([&] { RefreshTree(); entries = ScanScenarios(scenarioDirectory); });

        // 末端も同じ TreeNode で描き、各階層のラベルを一段ずつ下げる。
        ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,ImGui::GetTreeNodeToLabelSpacing());
        const auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth |
                           ImGuiTreeNodeFlags_DrawLinesToNodes;
        const auto click = [] { return ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen(); };
        const auto game = Utf8(project.game.filename());
        if (revealBranch) ImGui::SetNextItemOpen(true);
        const bool expanded = ImGui::TreeNodeEx(game.c_str(),flags | ImGuiTreeNodeFlags_DefaultOpen |
            (view == View::Flow ? ImGuiTreeNodeFlags_Selected : 0), "%s%s",game.c_str(),FlowDirty() ? " *" : "");
        if (click()) ShowFlow();
        std::function<void()> visit;
        if (expanded)
        {
            const bool dirty = doc.Dirty();
            for (const auto& scene : phases.scenes)
            {
                const bool current = scene == phases.draft.file.parent_path();
                const auto* data = tree.Data(phases,scene);
                const auto name = Utf8(scene.filename());
                if (current && revealBranch && view != View::Flow) ImGui::SetNextItemOpen(true);
                const bool focused = view == View::Flow && flow.selected == name;
                if (focused) ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.4f,.9f,.75f,1));
                const bool open = ImGui::TreeNodeEx(name.c_str(),flags |
                    (current && view == View::Scene ? ImGuiTreeNodeFlags_Selected : 0) |
                    (data ? 0 : ImGuiTreeNodeFlags_Leaf), "%s%s",name.c_str(),
                    data ? (current && phases.draft.Dirty() ? " *" : "") : (tree.errors.contains(scene) ? " !" : " +"));
                if (focused) ImGui::PopStyleColor();
                if (click()) visit = [this,scene] { VisitScene(scene); };
                if (!open) continue;
                if (!data)
                {
                    if (tree.errors.contains(scene)) ImGui::TextWrapped("%s",tree.errors.at(scene).c_str());
                    ImGui::TreePop();
                    continue;
                }
                for (const auto& [id,phase] : data->phases)
                {
                    const bool active = current && phases.selected == id;
                    const auto& baseline = phases.draft.baseline.phases;
                    const bool edited = current && (!baseline.contains(id) || baseline.at(id) != phase);
                    if (active && revealBranch && view != View::Flow) ImGui::SetNextItemOpen(true);
                    if (active && view == View::Scene) ImGui::PushStyleColor(ImGuiCol_Text,ImVec4(.4f,.9f,.75f,1));
                    const bool show = ImGui::TreeNodeEx(id.c_str(),flags |
                        (active && view == View::Phase ? ImGuiTreeNodeFlags_Selected : 0) |
                        (phase.events.empty() ? ImGuiTreeNodeFlags_Leaf : 0), "%s%s",id.c_str(),edited ? " *" : "");
                    if (active && view == View::Scene) ImGui::PopStyleColor();
                    if (click()) visit = [this,scene,id] { VisitBranch(scene,id); };
                    if (!show) continue;
                    for (const auto& talk : phase.events)
                    {
                        if (talk.scenario.empty()) continue;
                        const bool same = talk.scenario == doc.data.eventID;
                        const bool selectedTalk = active && fromPhase && view == View::Scenario && same;
                        ImGui::TreeNodeEx(&talk,flags | ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_Bullet |
                            ImGuiTreeNodeFlags_NoTreePushOnOpen | (selectedTalk ? ImGuiTreeNodeFlags_Selected : 0),
                            "%s%s",talk.scenario.c_str(),same && dirty ? " *" : "");
                        if (ImGui::IsItemClicked())
                            visit = [this,scene,id,key = talk.scenario] { VisitBranch(scene,id,key); };
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s / %s",talk.target.c_str(),talk.scenario.c_str());
                    }
                    ImGui::TreePop();
                }
                ImGui::TreePop();
            }
            ImGui::TreePop();
        }
        ImGui::PopStyleVar();
        revealBranch = false;
        if (visit) visit();
    }

    void Library()
    {
        ImGui::SeparatorText(Tr("Scenario library"));
        NewScenario(false);
        const char* scopes[] = {"Current phase","Current scene","All scenarios","No phase references"};
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##scope",Tr(scopes[static_cast<int>(tree.scope)])))
        {
            for (int i = 0; i < 4; ++i)
            {
                ImGui::BeginDisabled(i < 2 && phases.draft.file.empty());
                if (ImGui::Selectable(Tr(scopes[i]),tree.scope == static_cast<ScenarioScope>(i)))
                    tree.scope = static_cast<ScenarioScope>(i);
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        if (tree.scope == ScenarioScope::Unreferenced && !tree.errors.empty())
            ImGui::TextWrapped("%s",Tr("Cannot check all phase files."));
        const auto refs = tree.References(phases);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##filter", Tr("Find scenario ID"), &filter);
        const bool dirty = doc.Dirty();
        bool found = false, listed = false;
        for (auto& entry : entries)
        {
            const auto label = entry.id.empty() ? Utf8(entry.file.filename()) : entry.id;
            if (!tree.Visible(entry.id,refs) || label.find(filter) == std::string::npos)
            {
                continue;
            }
            found = true;
            ImGui::PushID(&entry);
            ImGui::BeginDisabled(!entry.error.empty());
            const bool current = entry.file == doc.file;
            listed |= current && entry.error.empty();
            if (ImGui::Selectable((label + (current && dirty ? " *" : "")).c_str(), view == View::Scenario && current))
            {
                if (tree.scope == ScenarioScope::Phase)
                    VisitBranch(phases.draft.file.parent_path(),phases.selected,entry.id);
                else ConfirmReplace(entry.file != doc.file && doc.Dirty(), [this, path = entry.file] {
                    if (path != doc.file) Open(path);
                    fromPhase = false;
                    view = View::Scenario;
                });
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
            if (ImGui::Selectable((doc.data.eventID + " *").c_str(),view == View::Scenario))
            {
                if (tree.scope == ScenarioScope::Phase && refs.contains(doc.data.eventID))
                    VisitBranch(phases.draft.file.parent_path(),phases.selected,doc.data.eventID);
                else
                {
                    fromPhase = false;
                    view = View::Scenario;
                    status.clear();
                }
            }
        }
        else if (!found)
            ImGui::TextWrapped("%s", Tr(entries.empty() ? "No scenario JSON files found." : "No matching scenarios"));
        if (view != View::Scenario || doc.file.empty()) return;
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("NODES"));
        for (int i = 0; i < static_cast<int>(Nodes().size()); ++i)
        {
            ImGui::PushID(i);
            if (ImGui::Selectable(Nodes()[i].id.c_str(), selected == i))
            {
                Select(i);
                Focus();
            }
            ImGui::PopID();
        }
    }

    void Route(toy::kit::ScenarioRoute& route)
    {
        const auto& registry = eventPanel.Registry();
        const std::string current = route.emission ? route.emission->event : "";
        const auto label = route.emission ? current : route.next.empty() ? Tr("End") : route.next;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##route", label.c_str()))
        {
            if (ImGui::Selectable(Label("End"), !route.emission && route.next.empty())) route = {};
            if (ImGui::BeginMenu(Label("Event")))
            {
                if (auto* desc = toy::kit::gear::EventMenu(registry,current,toy::kit::EventUse::Scenario); desc && current != desc->name)
                    route = {.emission=toy::kit::EventEmissionDesc{desc->name,toy::kit::gear::RequiredFields(*desc),{}}};
                ImGui::EndMenu();
            }
            for (const auto& node : Nodes())
                if (ImGui::Selectable(("> " + node.id).c_str(),route.next == node.id)) route = {.next=node.id};
            ImGui::EndCombo();
        }
        if (!route.emission) return;
        if (auto* desc = registry.Find(route.emission->event))
        {
            using toy::kit::EventScope;
            auto& emission = *route.emission;
            const auto defaultLabel = std::string(Tr("Default")) + " (" + toy::kit::ToString(desc->defaultScope) + ")";
            if (ImGui::BeginCombo(Label("Scope"),emission.scope ? toy::kit::ToString(*emission.scope) : defaultLabel.c_str()))
            {
                if (ImGui::Selectable(defaultLabel.c_str(),!emission.scope)) emission.scope.reset();
                for (auto scope : {EventScope::Game,EventScope::Scene,EventScope::Phase,EventScope::Broadcast})
                    if (ImGui::Selectable(toy::kit::ToString(scope),emission.scope == scope)) emission.scope = scope;
                ImGui::EndCombo();
            }
            const auto scope = emission.scope.value_or(desc->defaultScope);
            if (scope == EventScope::Self || scope == EventScope::Target)
                toy::kit::gear::EventProblem(Tr("Requires a character address."));
            toy::kit::gear::EditEventFields(*desc,emission.payload,true);
        }
        else toy::kit::gear::EventProblem(std::string(Tr("Undefined event"))+"  "+route.emission->event);
    }

    void Environment(toy::kit::ScenarioNode& node)
    {
        ImGui::SeparatorText(Tr("ENVIRONMENT"));
        const auto id = node.environment.value_or("");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##environment", id.empty() ? Tr("Keep current") : id.c_str()))
        {
            if (ImGui::IsWindowAppearing())
            {
                Try([&] { environments = ScanEnvironments(project.game); });
            }
            if (ImGui::Selectable(Label("Keep current"), id.empty()))
            {
                node.environment.reset();
            }
            if (ImGui::Selectable(Label("Default"), id == "Default"))
            {
                node.environment = "Default";
            }
            for (const auto& [preset, scenes] : environments)
            {
                std::string label = preset + "   /   ";
                for (const auto& scene : scenes)
                {
                    if (scene != scenes.front())
                    {
                        label += ", ";
                    }
                    label += scene;
                }
                if (ImGui::Selectable(label.c_str(), id == preset))
                {
                    node.environment = preset;
                }
            }
            if (environments.empty())
            {
                ImGui::TextWrapped("%s", Tr("Add with F10 → Environment → + Preset."));
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", Tr("Loads the chosen environment from the running scene when this line starts."));
        if (!id.empty() && id != "Default" && !environments.contains(id))
        {
            ImGui::TextWrapped("%s", Tr("The environment was not found."));
        }
    }

    // 会話シーンで使うカメラの位置や注視先を編集し、ショットの見え方を調整する。
    void Camera(toy::kit::ScenarioNode& node)
    {
        ImGui::Separator();
        bool enabled = node.camera.has_value();
        if (ImGui::Checkbox(Label("Camera"), &enabled))
        {
            if (enabled)
            {
                node.camera.emplace();
            }
            else
            {
                node.camera.reset();
            }
        }
        ImGui::SetItemTooltip("%s", Tr("Lines with this off keep the previous shot."));
        if (!enabled)
        {
            return;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(Label("Refresh markers")))
        {
            Try([&] { cameras = CameraOptions::Scan(project.game); });
        }

        auto& camera = *node.camera;
        auto& position = camera.position;
        const auto actor = camera.actor;
        ImGui::TextDisabled("%s", Tr("POSITION  /  Scene Marker"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##position", position.empty() ? Tr("Scene Marker...") : position.c_str()))
        {
            for (const auto& [scene, ids] : cameras.scenes)
            {
                ImGui::SeparatorText(scene.c_str());
                ImGui::PushID(scene.c_str());
                for (const auto& id : ids)
                {
                    if (ImGui::Selectable(id.c_str(), position == id))
                    {
                        position = id;
                    }
                }
                ImGui::PopID();
            }
            if (cameras.scenes.empty())
            {
                ImGui::TextDisabled("%s", Tr("No scene markers"));
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("%s", Tr("LOOK AT  /  Actor"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##actor", actor.empty() ? Tr("Look at actor...") : actor.c_str()))
        {
            for (const auto& [id, data] : cameras.actors)
            {
                if (ImGui::Selectable((id + "  /  " + data.name).c_str(), id == actor) && id != actor)
                {
                    cameras.ChangeActor(camera, id);
                }
            }
            ImGui::EndCombo();
        }
        const auto it = cameras.actors.find(camera.actor);
        ImGui::TextDisabled("%s", Tr("TARGET  /  Character Marker"));
        const auto marker = camera.marker;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##characterMarker", marker.empty() ? Tr("No Character Marker") : marker.c_str()))
        {
            if (ImGui::Selectable(Label("No Character Marker"), marker.empty()))
            {
                camera.marker.clear();
            }
            if (it != cameras.actors.end())
            {
                for (const auto& id : it->second.markers)
                {
                    if (ImGui::Selectable(id.c_str(), marker == id))
                    {
                        camera.marker = id;
                    }
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::TreeNode(Label("Manual IDs")))
        {
            ImGui::InputText(Label("Position"), &position);
            ImGui::InputText(Label("Actor"), &camera.actor);
            ImGui::InputText(Label("Marker"), &camera.marker);
            ImGui::TreePop();
        }
        if (position.empty() || camera.actor.empty())
        {
            ImGui::TextWrapped("%s", Tr("Select a camera position and an actor."));
        }
        else if (!std::ranges::any_of(cameras.scenes, [&](const auto& pair) {
                     return std::ranges::find(pair.second, position) != pair.second.end(); }))
        {
            ImGui::TextWrapped("%s", Tr("The camera position is not in the list."));
        }
        else if (it == cameras.actors.end())
        {
            ImGui::TextWrapped("%s", Tr("The actor ID is not in the character list."));
        }
        else if (!marker.empty() && std::ranges::find(it->second.markers, marker) == it->second.markers.end())
        {
            ImGui::TextWrapped("%s", Tr("This character has no such marker."));
        }

        float duration = camera.duration;
        if (ImGui::DragFloat(Label("Seconds"), &duration, .01f, 0, 0, "%.2f") && std::isfinite(duration))
        {
            camera.duration = std::max(0.f, duration);
        }
        ImGui::SetItemTooltip("%s", Tr("0 s cuts instantly. A positive value blends."));
        auto values = camera.offset;
        ImGui::TextUnformatted(Tr("Offset"));
        ImGui::SetNextItemWidth(-1);
        if (ImGui::DragFloat3("##offset", values.data(), .01f, 0, 0, "%.3f") &&
            std::ranges::all_of(values, [](float v) { return std::isfinite(v); }))
            camera.offset = values;
        ImGui::Separator();
    }

    void Inspector()
    {
        auto& node = Nodes()[selected];
        ImGui::PushID(selected);
        renameNode.Draw("NODE ID",node.id,[&](const std::string& id) {
            doc.data.Rename(selected,id);
        });
        if (doc.data.start == node.id)
        {
            ImGui::TextColored({.4f,.9f,.72f,1}, "%s", Tr("Start node"));
        }
        else if (ImGui::Button(Label("Set as start")))
        {
            doc.data.start = node.id;
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", Tr("SPEAKER  /  blank for narration"));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##speaker", &node.speaker);
        ImGui::TextDisabled("%s", Tr("TEXT"));
        ImGui::InputTextMultiline("##text", &node.text, {-1, ImGui::GetTextLineHeight() * 6});
        Environment(node);
        Camera(node);
        if (node.choices.empty())
        {
            ImGui::TextDisabled("%s", Tr("NEXT"));
            if (focusRoute == 0) ImGui::SetScrollHereY(.15f);
            focusRoute = -1;
            Route(node.routes.front());
        }
        else
        {
            auto& choices = node.choices;
            int remove = -1, up = -1;
            for (int i = 0; i < static_cast<int>(choices.size()); ++i)
            {
                ImGui::PushID(i);
                ImGui::Separator();
                ImGui::TextDisabled(Tr("CHOICE %d"), i+1);
                if (i == focusRoute)
                {
                    ImGui::SetScrollHereY(.15f);
                    focusRoute = -1;
                }
                ImGui::SameLine();
                if (ImGui::RadioButton(Label("Default"), node.defaultChoice == i))
                {
                    node.defaultChoice = i;
                }
                ImGui::SameLine();
                if (toy::kit::gear::editor::DangerButton(Label("Remove"), {}, true))
                {
                    remove = i;
                }
                if (i > 0)
                {
                    ImGui::SameLine();
                    if (ImGui::SmallButton(Label("Up")))
                    {
                        up = i;
                    }
                }
                ImGui::SetNextItemWidth(-1);
                ImGui::InputText("##choice", &choices[i]);
                Route(node.routes[i]);
                ImGui::PopID();
            }
            if (up > 0)
            {
                doc.data.MoveChoiceUp(selected, up);
            }
            if (remove >= 0)
            {
                doc.data.RemoveChoice(selected, remove);
            }
        }
        if (ImGui::Button(Label("+ Choice")))
        {
            doc.data.AddChoice(selected);
        }
        ImGui::Spacing();
        ImGui::Separator();
        if (toy::kit::gear::editor::DangerButton(Label("Delete node")))
        {
            ImGui::OpenPopup(Label("Delete?"));
        }
        if (ImGui::BeginPopup(Label("Delete?")))
        {
            if (ImGui::Button(Label("Confirm delete")))
            {
                Try([&] {
                    doc.data.Remove(selected);
                    positions.erase(positions.begin() + selected);
                    Select(doc.data.Find(doc.data.start));
                });
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }

    int drag = -1;
    int socket = -1;

    void StorePositions()
    {
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            Nodes()[i].editorPos = {positions[i].x, positions[i].y};
        }
    }

    void Canvas()
    {
        const auto origin = ImGui::GetCursorScreenPos();
        auto size = ImGui::GetContentRegionAvail();
        if (size.x < 1 || size.y < 1)
        {
            return;
        }
        ImGui::InvisibleButton("graph", size);
        const auto& io = ImGui::GetIO();
        const auto mouse = io.MousePos;
        auto point = [&](float x, float y) {
            return ImVec2(origin.x + pan.x + x * zoom, origin.y + pan.y + y * zoom);
        };
        constexpr float width = 280;
        if (ImGui::IsItemHovered() && io.MouseWheel != 0)
        {
            const float old = zoom;
            zoom = std::clamp(old * std::pow(1.12f, io.MouseWheel), .45f, 1.65f);
            pan.x += (mouse.x - origin.x - pan.x) * (1 - zoom / old);
            pan.y += (mouse.y - origin.y - pan.y) * (1 - zoom / old);
        }
        auto hitNode = [&] {
            for (int i = static_cast<int>(positions.size()) - 1; i >= 0; --i)
            {
                const auto p = point(positions[i].x, positions[i].y);
                if (mouse.x >= p.x && mouse.x < p.x + width * zoom &&
                    mouse.y >= p.y && mouse.y < p.y + Height(i) * zoom)
                {
                    return i;
                }
            }
            return -1;
        };
        auto port = [&](int index, int row) {
            return point(positions[index].x + width, positions[index].y + 105 + row * 26);
        };
        if (ImGui::IsItemActivated())
        {
            drag = hitNode();
            socket = -1;
            for (int i = static_cast<int>(positions.size()) - 1; i >= 0 && socket < 0; --i)
            {
                const auto& node = Nodes()[i];
                int rows = !node.choices.empty() ? static_cast<int>(node.choices.size()) : 1;
                for (int n = 0; n < rows; ++n)
                {
                    auto p = port(i,n);
                    if (std::abs(mouse.x - p.x) <= 9 && std::abs(mouse.y - p.y) <= 9)
                    {
                        drag = i;
                        socket = n;
                        break;
                    }
                }
            }
            if (drag >= 0)
            {
                Select(drag);
            }
        }
        if (socket >= 0 && ImGui::IsItemDeactivated())
        {
            const int target = hitNode();
            if (target >= 0 && io.MouseDragMaxDistanceSqr[0] > 36.f)
            {
                auto& node = Nodes()[drag];
                auto& route = node.routes[socket];
                route = {};
                route.next = Nodes()[target].id;
            }
            socket = -1;
        }
        if (socket < 0 && ImGui::IsItemActive() && ImGui::IsMouseDragging(0))
        {
            if (drag < 0)
            {
                pan.x += io.MouseDelta.x;
                pan.y += io.MouseDelta.y;
            }
            else
            {
                auto& p = positions[drag];
                p.x += io.MouseDelta.x / zoom;
                p.y += io.MouseDelta.y / zoom;
                Nodes()[drag].editorPos = {p.x,p.y};
            }
        }

        auto* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, {origin.x+size.x, origin.y+size.y}, true);
        draw->AddRectFilled(origin, {origin.x+size.x, origin.y+size.y}, IM_COL32(18,24,33,255));
        const float step = 28 * zoom;
        for (float x = std::fmod(pan.x, step); x < size.x; x += step)
        {
            for (float y = std::fmod(pan.y, step); y < size.y; y += step)
            {
                draw->AddCircleFilled({origin.x+x,origin.y+y}, 1, IM_COL32(54,67,82,255), 4);
            }
        }
        constexpr auto mint = IM_COL32(103,226,192,255);
        constexpr auto blue = IM_COL32(123,181,250,255);
        constexpr auto gold = IM_COL32(255,199,112,255);
        constexpr auto white = IM_COL32(234,241,251,255);
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            auto& node = Nodes()[i];
            const auto p = positions[i];
            auto link = [&](toy::kit::ScenarioRoute& route, int row) {
                if (route.next.empty())
                {
                    return;
                }
                int target = doc.data.Find(route.next);
                if (target < 0)
                {
                    return;
                }
                auto q = positions[target];
                auto a = point(p.x+width, p.y+105+row*26);
                auto b = point(q.x+width, q.y+16);
                auto color = i == selected || target == selected ? mint : blue;
                float bend = (42 + 18*row) * zoom;
                draw->AddBezierCubic(a, {a.x+bend,a.y}, {b.x+bend,b.y}, b, color, 2);
                draw->AddTriangleFilled(b, {b.x+9,b.y-5}, {b.x+9,b.y+5}, color);
            };
            int row = 0;
            for (auto& route : node.routes) link(route, row++);
        }
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            auto& node = Nodes()[i];
            const auto p = positions[i];
            auto at = [&](float x, float y){ return point(p.x+x,p.y+y); };
            const auto a = at(0,0), b = at(width,Height(i));
            if (b.x < origin.x || a.x > origin.x+size.x || b.y < origin.y || a.y > origin.y+size.y)
            {
                continue;
            }
            const bool start = node.id == doc.data.start;
            draw->AddRectFilled(a,b,IM_COL32(35,46,60,255),7);
            draw->AddRect(a,b,i == selected ? mint : IM_COL32(75,95,118,255),7.f,2.f);
            auto text = [&](float y, ImU32 color, const std::string& value) {
                draw->PushClipRect(at(10,y),at(width-10,y+21),true);
                draw->AddText(ImGui::GetFont(),16*zoom,at(12,y),color,value.c_str());
                if (socket >= 0 && ImGui::IsItemActive())
                {
                    const auto a = port(drag,socket);
                    draw->AddBezierCubic(a, {a.x+50,a.y}, {mouse.x-50,mouse.y}, mouse, mint, 3);
                }
                draw->PopClipRect();
            };
            text(8,start ? mint : blue,(start ? Tr("START   ") : "") + node.id +
                    (node.environment.has_value() ? "   /   " + *node.environment : ""));
            text(34,white,(node.speaker.empty() ? Tr("Narration") : node.speaker) +
                    (node.camera.has_value() ? "   /   " + node.camera->position : ""));
            text(59,IM_COL32(188,202,220,255),node.text);
            draw->AddLine(at(10,85),at(width-10,85),IM_COL32(67,84,106,255));
            auto row = [&](toy::kit::ScenarioRoute& route, int n, const std::string& title) {
                auto color = route.emission ? gold : blue;
                text(96+26*n,color,title + Destination(route));
                draw->AddCircleFilled(at(width,105+26*n),4*zoom,color);
            };
            for (int n = 0; n < static_cast<int>(node.routes.size()); ++n)
                row(node.routes[n], n, node.choices.empty() ? "" : node.choices[n]);
        }
        if (socket >= 0 && ImGui::IsItemActive())
        {
            const auto a = port(drag,socket);
            draw->AddBezierCubic(a, {a.x+50,a.y}, {mouse.x-50,mouse.y}, mouse, mint, 3);
        }
        draw->PopClipRect();
    }

    std::string scenarioID, createError, speaker, playerRole;
    Preview preview;
    bool fromSelection = false;
    bool resetScroll = false;

    void CreateScenario(const std::string& id, const std::string& npc, const std::string& role)
    {
        toy::kit::ScenarioFile draft;
        draft.New(scenarioDirectory,id);
        if (!npc.empty())
        {
            auto available = ScenarioTree::Speakers(phases);
            if (std::ranges::find(available,npc) == available.end() || role.empty() || role == npc)
                throw std::invalid_argument(Tr("Show an NPC without a talk trigger first."));
        }
        ConfirmReplace(doc.Dirty(), [this, draft = std::move(draft), npc, role]() mutable {
            Load(std::move(draft));
            filter.clear();
            fromPhase = !npc.empty();
            view = View::Scenario;
            if (fromPhase)
            {
                phases.draft.LinkDraft(phases.selected,{npc,doc.data.eventID,role,Tr("Talk")});
                revealBranch = true;
                tree.scope = ScenarioScope::Phase;
                status = Tr("Save the scenario first, then save the phase.");
            }
            else
            {
                tree.scope = ScenarioScope::All;
                status = Tr("Enter text and save to create the scenario.");
            }
        });
    }

    void NewScenario(bool linked)
    {
        const auto speakers = linked ? ScenarioTree::Speakers(phases) : std::vector<std::string>{};
        ImGui::BeginDisabled(project.game.empty());
        if (ImGui::Button(Label("New scenario")))
        {
            scenarioID.clear();
            speaker = speakers.empty() ? "" : speakers.front();
            playerRole = "Player";
            if (linked)
            {
                const auto& talks = phases.Phases().at(phases.selected).events;
                if (!talks.empty()) playerRole = talks.front().playerRole;
            }
            createError.clear();
            ImGui::OpenPopup(Label("New scenario"));
        }
        ImGui::EndDisabled();
        ImGui::SetNextWindowSize({430, 0}, ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal(Label("New scenario"), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::TextDisabled("%s", Utf8(scenarioDirectory.lexically_relative(project.game.parent_path())).c_str());
        if (linked)
        {
            ImGui::Text("%s / %s",Utf8(phases.draft.file.parent_path().filename()).c_str(),phases.selected.c_str());
            if (speakers.empty()) ImGui::TextWrapped("%s",Tr("Show an NPC without a talk trigger first."));
            else PhaseEditor::Pick("NPC",speaker,speakers);
            ImGui::InputText(Label("Player role"), &playerRole);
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
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1,.55f,.42f,1));
            ImGui::TextWrapped("%s", createError.c_str());
            ImGui::PopStyleColor();
        }
        const bool ready = !linked || (!speaker.empty() && !playerRole.empty() && speaker != playerRole);
        ImGui::BeginDisabled(!ready);
        const bool create = ImGui::Button(Label("Create"));
        ImGui::EndDisabled();
        if (ready && (create || enter))
        {
            try
            {
                CreateScenario(scenarioID,linked ? speaker : std::string{},playerRole);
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

    // 会話のプレビューを進め、選択肢や台詞の切り替えを実際の流れに沿って確認する。
    void PreviewDialog()
    {
        if (ImGui::Button(Label("Preview")))
        {
            Try([&] {
                preview.Start(doc.data, project.CurrentEvents(), fromSelection ? Nodes()[selected].id : "");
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
        ImGui::TextColored({.4f,.9f,.75f,1}, "%s   /   %s", doc.data.eventID.c_str(), preview.Node().c_str());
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
                ImGui::TextColored({1,.8f,.44f,1}, Tr("Event  /  %s"), preview.Event().c_str());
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
            Select(doc.data.Find(preview.Node()));
            Focus();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void FollowReference(const toy::kit::gear::CatalogReference& ref)
    {
        using namespace toy::kit;
        const bool scenario = ref.use == EventUse::Scenario;
        if (!ref.CanNavigate()) return;
        const bool gameFlow = ref.use == EventUse::SceneTransition;
        const bool replace = scenario ? ref.file != doc.file : !gameFlow && ref.file != phases.draft.file;
        ConfirmReplace(replace && (scenario ? doc.Dirty() : phases.draft.Dirty()), [this, ref, scenario, gameFlow, replace] {
            auto check = [&](const auto& data) {
                if (!MatchesReference(ref, data))
                    throw std::runtime_error(std::string(Tr("The file has changed. Open it again.")) + " " + ref.DisplayLocation());
            };
            if (gameFlow)
            {
                EnsureFlow();
                check(flow.flow);
                ShowFlow();
                flow.selected = ref.location.ownerID;
                const auto& scene = flow.flow.scenes.at(ref.location.ownerID);
                flow.pan = {24 - scene.x, 24 - scene.y};
                flow.focusRoute = ref.location.routeIndex;
            }
            else if (scenario)
            {
                toy::kit::ScenarioFile next;
                if (replace) next.Open(ref.file);
                check((replace ? next : doc).data.Build());
                if (replace) Load(std::move(next));
                Select(doc.data.Find(ref.location.ownerID));
                Focus();
                focusRoute = ref.location.routeIndex;
                view = View::Scenario;
            }
            else
            {
                PhaseDraft next;
                if (replace) next.Open(ref.file.parent_path());
                check((replace ? next : phases.draft).data);
                if (replace) phases.draft = std::move(next);
                SyncScene(phases.draft.file.parent_path());
                phases.Select(ref.location.ownerID);
                phases.focus = true;
                phases.matrix = false;
                phases.focusRoute = ref.location.routeIndex;
                view = View::Scene;
            }
            fromPhase = false;
            tree.scope = view == View::Scene ? ScenarioScope::Scene : ScenarioScope::All;
            revealBranch = view == View::Scene;
        });
    }

    void SyncScene(const fs::path& scene)
    {
        const auto id = Utf8(scene.filename());
        if (flowOpened && flow.flow.scenes.contains(id)) flow.selected = id;
    }

    void VisitScene(const fs::path& scene)
    {
        const bool replace = phases.draft.file != scene / "Phases.json";
        ConfirmReplace(replace && phases.draft.Dirty(), [this, scene, replace] {
            if (replace) phases.Open(scene);
            tree.scope = ScenarioScope::Scene;
            filter.clear();
            revealBranch = true;
            phases.matrix = false;
            SyncScene(scene);
            phases.focus = true;
            fromPhase = false;
            view = View::Scene;
            if (!phases.draft.source) status = Tr("New phase draft. Save to create Phases.json.");
        });
    }

    void FollowScene()
    {
        const auto id = std::exchange(flow.openScene, {});
        RefreshTree();
        for (const auto& scene : phases.scenes)
        {
            if (Utf8(scene.filename()) == id)
            {
                VisitScene(scene);
                return;
            }
        }
        status = std::string(Tr("Missing scene folder")) + "  " + id;
    }

    void Breadcrumbs()
    {
        if (view == View::Flow || project.game.empty()) return;
        ImGui::PushID("Navigation");
        auto crumb = [](const std::string& name) {
            const bool clicked = ImGui::SmallButton(name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("/");
            ImGui::SameLine();
            return clicked;
        };
        const bool game = crumb(Utf8(project.game.filename()));
        const auto folder = phases.draft.file.parent_path();
        bool scene = false, phase = false;
        if (view == View::Scene)
            ImGui::TextUnformatted(Utf8(folder.filename()).c_str());
        else if (view == View::Phase || fromPhase)
        {
            ImGui::PushID("Scene");
            scene = crumb(Utf8(folder.filename()));
            ImGui::PopID();
            if (view == View::Phase) ImGui::TextUnformatted(phases.selected.c_str());
            else phase = crumb(phases.selected);
        }
        else
        {
            ImGui::TextDisabled("%s /",Tr("Scenario library"));
            ImGui::SameLine();
        }
        if (view == View::Scenario) ImGui::TextUnformatted(doc.data.eventID.c_str());
        ImGui::PopID();
        if (game) ShowFlow();
        if (scene) VisitScene(folder);
        if (phase) VisitBranch(folder,phases.selected);
    }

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
                phases.Open(phases.draft.file.parent_path());
                if (phases.Phases().contains(id)) phases.Select(id);
                else VisitScene(phases.draft.file.parent_path());
                tree.Refresh(phases);
            });
        }
        ImGui::SameLine();
        if (ImGui::Button(Label("Save")) || SaveShortcut())
        {
            Try([&] {
                phases.draft.Save(scenarioDirectory, project.CurrentEvents());
                tree.Refresh(phases);
                status = Tr("Saved  ") + Utf8(phases.draft.file);
            });
        }
        ImGui::SameLine();
        if (view == View::Phase)
        {
            NewScenario(true);
            return;
        }
        if (ImGui::RadioButton(Label("Graph"),!phases.matrix)) phases.matrix = false;
        ImGui::SameLine();
        if (ImGui::RadioButton(Label("Spawn matrix"),phases.matrix)) phases.matrix = true;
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

    void ReloadScenario()
    {
        entries = ScanScenarios(scenarioDirectory);
        cameras = CameraOptions::Scan(project.game);
        environments = ScanEnvironments(project.game);
        if (doc.file.empty() || !fs::exists(doc.file))
        {
            phases.draft.DiscardDraft();
            doc = {};
            fromPhase = false;
            return;
        }
        const bool linked = fromPhase;
        Open(doc.file);
        const auto it = phases.Phases().find(phases.selected);
        fromPhase = linked && it != phases.Phases().end() &&
            std::ranges::any_of(it->second.events,[&](const auto& talk) { return talk.scenario == doc.data.eventID; });
        revealBranch = fromPhase;
        if (linked && !fromPhase) tree.scope = ScenarioScope::All;
    }

    void ScenarioToolbar()
    {
        if (ImGui::Button(Label("Reload")) && !project.game.empty())
        {
            ConfirmReplace(doc.Dirty(), [this] { ReloadScenario(); });
        }
        if (!doc.file.empty())
        {
            ImGui::SameLine();
            if (ImGui::Button(Label("Save")) || SaveShortcut())
            {
                Save();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("+ Node")))
            {
                auto p = positions[selected];
                p.x += 326;
                for (int i = 0; i < static_cast<int>(positions.size()); ++i)
                {
                    if (std::abs(positions[i].x - p.x) < 300)
                    {
                        p.y = std::max(p.y, positions[i].y + Height(i) + 42);
                    }
                }
                Select(doc.data.Add());
                positions.push_back(p);
                StorePositions();
                Focus();
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Arrange")))
            {
                Arrange();
                for (auto& node : Nodes())
                {
                    node.editorPos.reset();
                }
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Focus")))
            {
                Focus();
            }
            ImGui::SameLine();
            PreviewDialog();
            ImGui::SameLine();
            ImGui::Text("%s%s",doc.data.eventID.c_str(),doc.Dirty() ? "  *" : "");
        }
    }

    void DrawDocument()
    {
        if (view == View::Scenario) ScenarioToolbar();
        else PhaseToolbar();
        if (status.empty() && !(view == View::Scene && phases.matrix))
        {
            const char* hint = view == View::Scene ? "Select a phase to edit transitions. Double-click for spawn states and talk triggers."
                : view == View::Phase ? "Edit spawn states and talk triggers for this phase."
                : "Drag a dot to connect  /  Drag background to pan  /  Wheel to zoom";
            ImGui::TextDisabled("%s",Tr(hint));
        }
        else if (!status.empty())
        {
            ImGui::PushStyleColor(ImGuiCol_Text,error ? ImVec4(1,.55f,.42f,1) : ImVec4(.4f,.9f,.75f,1));
            ImGui::TextWrapped("%s",status.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::Separator();
        const float available = ImGui::GetContentRegionAvail().x;
        const float right = std::min(375.f, available * .34f);
        if (view == View::Scene && phases.matrix && !phases.draft.file.empty())
        {
            ImGui::BeginChild("MatrixPanel",{0,0},true);
            phases.Matrix();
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
            ImGui::TextColored({.4f,.9f,.75f,1},"%s",phases.selected.c_str());
            phases.Transitions(eventPanel.Registry());
            ImGui::EndChild();
            if (previous != phases.selected) revealBranch = true;
            if (openDetails) VisitBranch(phases.draft.file.parent_path(),phases.selected);
        }
        else if (view == View::Phase)
        {
            ImGui::BeginChild("PhaseSpawns",{available*.46f,0},true);
            ImGui::SeparatorText(Tr("Spawn states"));
            phases.States({phases.selected},false);
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("PhaseTriggers",{0,0},true);
            phases.TalkTriggers(entries);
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
            Canvas();
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::BeginChild("Inspector",{0,0},true);
            Inspector();
            ImGui::EndChild();
        }
    }

    void Draw()
    {
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("Game Flow Designer", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        GameSelector();
        ImGui::SameLine();
        eventPanel.Draw(project);
        if (auto ref = eventPanel.TakeJump()) FollowReference(*ref);
        ImGui::Separator();
        ImGui::BeginChild("ProjectTree",{std::clamp(ImGui::GetContentRegionAvail().x*.22f,215.f,345.f),0},true);
        if (!project.game.empty())
        {
            ProjectTree();
            Library();
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("Editor");
        Breadcrumbs();
        if (view == View::Flow)
        {
            ImGui::PushID("Flow");
            const auto previous = flow.selected;
            if (!status.empty()) ImGui::TextWrapped("%s",status.c_str());
            if (flowOpened) flow.Draw();
            if (flow.selected != previous) revealBranch = true;
            if (std::exchange(flow.reload, false))
                ConfirmReplace(flow.Dirty(), [this] { flow.Open(); });
            if (!flow.openScene.empty()) FollowScene();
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
