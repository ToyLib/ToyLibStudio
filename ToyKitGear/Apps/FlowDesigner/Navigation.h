#pragma once
#include "KitCore/Project/DefinitionPaths.h"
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

struct Navigation
{
    studio::Projects projects;
    std::vector<fs::path> games{projects.FindGames()};
    studio::Project project;
    fs::path scenarioDirectory;
    std::vector<Entry> entries;
    toy::kit::ScenarioFile doc;
    PhaseEditor phases;
    ScenarioTree tree;
    bool revealBranch{};
    toy::kit::gear::EventPanel eventPanel;
    FlowEditor flow{project, eventPanel};
    enum class View { Flow, Scene, Phase, Scenario };
    View view{View::Scenario};
    bool flowOpened{};
    bool fromPhase{};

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
        if (firstOpen && !phases.draft.file.empty())
        {
            SyncScene(phases.draft.file.parent_path());
        }
        tree.scope = ScenarioScope::All;
        fromPhase = false;
        view = View::Flow;
        status.clear();
    }

    CameraOptions cameras;
    EnvironmentOptions environments;
    std::string status, filter;
    bool error{};
    int selected{}, focusRoute{-1};
    bool centerScenario{};
    std::vector<ImVec2> positions;
    ImVec2 pan{24, 24};
    float zoom{1};
    std::function<void()> pending;

    Navigation(const Navigation&) = delete;
    Navigation& operator=(const Navigation&) = delete;

    Navigation(const fs::path& game, const fs::path& logical)
    {
        eventPanel.navigation = true;
        Try([&] {
            if (!game.empty())
            {
                Switch(game, projects.Get(game).Paths().Resolve(logical));
                return;
            }
            if (games.empty())
            {
                throw std::runtime_error(Tr("No KitGear projects found."));
            }
            auto it = std::find_if(games.begin(), games.end(), [this](const auto& path) {
                return fs::exists(projects.Get(path).Paths().Source(toy::kit::DefinitionPaths::Flow()));
            });
            Switch(it == games.end() ? games.front() : *it);
            ShowFlow();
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
        centerScenario = false;
        focusRoute = -1;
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
                for (auto& route : node.routes)
                {
                    enqueue(route);
                }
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
        next.Open(project.Paths(), path);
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
        const auto& next = projects.Get(path);
        auto directory = next.Scenarios();
        auto list = ReadScenarios(next.Paths()).files;
        auto nextCameras = CameraOptions::Scan(next.Paths());
        auto nextEnvironments = ScanEnvironments(next.Paths());
        cameras = std::move(nextCameras);
        environments = std::move(nextEnvironments);
        project = next;
        scenarioDirectory = std::move(directory);
        entries = std::move(list);
        doc = {};
        phases = {};
        tree = {};
        RefreshTree();
        flowOpened = false;
        fromPhase = false;
        view = prefer.filename() == toy::kit::DefinitionPaths::SceneFilename(toy::kit::DefinitionPaths::SceneFile::Phases) && prefer.parent_path().parent_path() ==
            project.Paths().Directory(toy::kit::DefinitionPaths::Scenes) ? View::Scene : View::Scenario;
        if (prefer == flow.File())
        {
            ShowFlow();
        }
        if (view == View::Scene)
        {
            revealBranch = true;
            phases.Open(project.Paths(), prefer.parent_path());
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
            doc.Save(project.Paths(), project.CurrentEvents());
            if (creating)
            {
                phases.draft.draftLink.reset();
                entries = ReadScenarios(project.Paths()).files;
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

    void RefreshTree()
    {
        phases.ScanScenes(project.Paths());
        tree.Refresh(phases, project.Paths());
    }

    // 別シーンの台本を直接開く場合も、両方の読込が成功してから下書きを置き換える。
    void VisitBranch(fs::path scene, std::string phaseID, std::string scenario = {})
    {
        const bool changeScene = toy::kit::DefinitionPaths::SceneFileIn(scene, toy::kit::DefinitionPaths::SceneFile::Phases) != phases.draft.file;
        const bool changeDoc = !scenario.empty() && scenario != doc.data.eventID;
        ConfirmReplace((changeScene && phases.draft.Dirty()) || (changeDoc && doc.Dirty()),
                       [this, scene, phaseID, scenario, changeScene, changeDoc] {
            PhaseDraft next;
            if (changeScene)
            {
                next.Open(project.Paths(), scene);
            }
            const auto& data = changeScene ? next.data : phases.draft.data;
            const auto& phase = data.phases.at(phaseID);
            if (!scenario.empty() && std::ranges::none_of(phase.events, [&](const auto& trigger) {
                return trigger.scenario == scenario;
            }))
            {
                throw std::runtime_error(Tr("The file has changed. Open it again."));
            }
            if (changeDoc)
            {
                auto it = std::ranges::find_if(entries, [&](const auto& e) {
                    return e.id == scenario && e.error.empty();
                });
                if (it == entries.end())
                {
                    throw std::runtime_error(std::string(Tr("Missing scenario")) + "  " + scenario);
                }
                toy::kit::ScenarioFile incoming;
                incoming.Open(project.Paths(), it->file);
                if (incoming.data.eventID != scenario)
                {
                    throw std::runtime_error(Tr("The file has changed. Open it again."));
                }
                Load(std::move(incoming));
            }
            if (changeScene)
            {
                phases.draft = std::move(next);
            }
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

    void StorePositions()
    {
        for (int i = 0; i < static_cast<int>(positions.size()); ++i)
        {
            Nodes()[i].editorPos = {positions[i].x, positions[i].y};
        }
    }

    void CreateScenario(const std::string& id, const std::string& npc)
    {
        toy::kit::ScenarioFile draft;
        draft.New(project.Paths(), scenarioDirectory,id);
        if (!npc.empty())
        {
            auto available = ScenarioTree::Speakers(phases);
            if (std::ranges::find(available,npc) == available.end())
            {
                throw std::invalid_argument(Tr("Show an interactive NPC without a scene slot first."));
            }
        }
        ConfirmReplace(doc.Dirty(), [this, draft = std::move(draft), npc]() mutable {
            Load(std::move(draft));
            filter.clear();
            fromPhase = !npc.empty();
            view = View::Scenario;
            if (fromPhase)
            {
                phases.draft.LinkDraft(phases.selected,{npc,doc.data.eventID});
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

    void FollowScenario(const toy::kit::ScenarioTrace& trace, bool route)
    {
        const bool replace = doc.file.empty() || doc.data.eventID != trace.eventID;
        ConfirmReplace(replace && doc.Dirty(), [this, trace, route, replace]
        {
            // 同じ台本なら編集中の内容を維持し、別の台本は検証後に交換する。
            toy::kit::ScenarioFile next;
            if (replace)
            {
                const auto scenarios = ReadScenarios(project.Paths());
                const auto it = std::ranges::find_if(scenarios.files, [&](const auto& entry)
                {
                    return entry.error.empty() && entry.id == trace.eventID;
                });
                if (it == scenarios.files.end())
                {
                    throw std::runtime_error(std::string(Tr("Missing scenario")) + "  " + trace.eventID);
                }
                next.Open(project.Paths(), it->file);
            }
            const auto& data = (replace ? next : doc).data;
            const auto* selection = route && trace.selection ? &*trace.selection : nullptr;
            const auto& id = selection ? selection->lineID : trace.lineID;
            const int index = data.Find(id);
            if (data.eventID != trace.eventID || index < 0 || (route && !selection))
            {
                throw std::runtime_error(Tr("No node matches the history entry. ") + trace.eventID + " / " + id);
            }
            if (selection)
            {
                const auto& node = data.nodes[index];
                const auto i = static_cast<size_t>(selection->index);
                if (i >= node.routes.size() || node.routes[i] != selection->route ||
                    (selection->choice ? i >= node.choices.size() || node.choices[i] != *selection->choice
                                       : !node.choices.empty()))
                {
                    throw std::runtime_error(Tr("No branch matches the history entry. ") + trace.eventID + " / " + id);
                }
            }
            if (replace)
            {
                Load(std::move(next));
            }
            Select(index);
            centerScenario = true;
            focusRoute = selection ? selection->index : -1;
            view = View::Scenario;
            fromPhase = false;
            tree.scope = ScenarioScope::All;
            revealBranch = false;
        });
    }

    void FollowPhase(const fs::path& file, const std::string& phase, int index,
                     std::function<void(const PhaseDraft&)> validate)
    {
        const bool replace = file != phases.draft.file;
        ConfirmReplace(replace && phases.draft.Dirty(), [this, file, phase, index, replace, validate]
        {
            PhaseDraft next;
            if (replace)
            {
                next.Open(project.Paths(), file.parent_path());
            }
            validate(replace ? next : phases.draft);
            if (replace)
            {
                phases.draft = std::move(next);
            }
            SyncScene(phases.draft.file.parent_path());
            phases.Select(phase);
            phases.focus = true;
            phases.matrix = false;
            phases.focusRoute = index;
            view = View::Scene;
            fromPhase = false;
            tree.scope = ScenarioScope::Scene;
            revealBranch = true;
        });
    }

    void FollowReference(const toy::kit::CatalogReference& ref)
    {
        using namespace toy::kit;
        const bool scenario = ref.use == EventUse::Scenario;
        if (!ref.CanNavigate())
        {
            return;
        }
        if (ref.use == EventUse::PhaseTransition)
        {
            FollowPhase(ref.file, ref.location.ownerID, ref.location.routeIndex, [ref](const PhaseDraft& draft)
            {
                if (!MatchesReference(ref, draft.data))
                {
                    throw std::runtime_error(std::string(Tr("The file has changed. Open it again.")) + " " + ref.DisplayLocation());
                }
            });
            return;
        }
        const bool replace = scenario && ref.file != doc.file;
        ConfirmReplace(replace && doc.Dirty(), [this, ref, scenario, replace] {
            auto check = [&](const auto& data) {
                if (!MatchesReference(ref, data))
                {
                    throw std::runtime_error(std::string(Tr("The file has changed. Open it again.")) + " " + ref.DisplayLocation());
                }
            };
            if (!scenario)
            {
                EnsureFlow();
                check(flow.flow);
                ShowFlow();
                flow.selected = ref.location.ownerID;
                const auto& scene = flow.flow.scenes.at(ref.location.ownerID);
                flow.pan = {24 - scene.x, 24 - scene.y};
                flow.focusRoute = ref.location.routeIndex;
            }
            else
            {
                toy::kit::ScenarioFile next;
                if (replace)
                {
                    next.Open(project.Paths(), ref.file);
                }
                check((replace ? next : doc).data.Build());
                if (replace)
                {
                    Load(std::move(next));
                }
                Select(doc.data.Find(ref.location.ownerID));
                Focus();
                focusRoute = ref.location.routeIndex;
                view = View::Scenario;
            }
            fromPhase = false;
            tree.scope = view == View::Scene ? ScenarioScope::Scene : ScenarioScope::All;
            revealBranch = view == View::Scene;
        });
    }

    void SyncScene(const fs::path& scene)
    {
        const auto id = Utf8(scene.filename());
        if (flowOpened && flow.flow.scenes.contains(id))
        {
            flow.selected = id;
        }
    }

    void VisitScene(const fs::path& scene)
    {
        const bool replace = phases.draft.file != toy::kit::DefinitionPaths::SceneFileIn(scene, toy::kit::DefinitionPaths::SceneFile::Phases);
        ConfirmReplace(replace && phases.draft.Dirty(), [this, scene, replace] {
            if (replace)
            {
                phases.Open(project.Paths(), scene);
            }
            tree.scope = ScenarioScope::Scene;
            filter.clear();
            revealBranch = true;
            phases.matrix = false;
            SyncScene(scene);
            phases.focus = true;
            fromPhase = false;
            view = View::Scene;
            if (!phases.draft.source)
            {
                status = Tr("New phase draft. Save to create Phases.json.");
            }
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

    void ReloadScenario()
    {
        entries = ReadScenarios(project.Paths()).files;
        cameras = CameraOptions::Scan(project.Paths());
        environments = ScanEnvironments(project.Paths());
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
            std::ranges::any_of(it->second.events,[&](const auto& trigger) { return trigger.scenario == doc.data.eventID; });
        revealBranch = fromPhase;
        if (linked && !fromPhase)
        {
            tree.scope = ScenarioScope::All;
        }
    }
};
} // namespace flow_designer
