#include "KitPhase/PhaseJson.h"
#include "GearUI/Theme.h"
#include "GearEditor/SceneSelector.h"
#include "GearEditor/SceneViewer.h"
#include "Input/ToolShortcuts.h"
#include "KitCore/GameFlow.h"
#include "KitCore/DefinitionPaths.h"
#include "Engine/Core/Application.h"
#include "Utils/Log.h"
#include <imgui.h>
#include <algorithm>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

SceneSelector::SceneSelector(toy::Application* app) : mScreen(app)
{
    mScreen.SetModal(true);
    mScreen.SetTransition({.duration = 0.f});
    mScreen.SetPausesGame(true);
}

void SceneSelector::Open(GameFlow& flow, const SceneViewer& viewer)
{
    auto* gui = ImGuiSystem::Get(*mScreen.GetApp());
    if (IsOpen() || !gui || !gui->CanEditScenes() || !flow.IsSceneReady())
    {
        return;
    }
    mEvents = flow.SubscribeSceneEvents([this](GameFlow::SceneEvent event) {
        if (event == GameFlow::SceneEvent::ChangeAccepted || event == GameFlow::SceneEvent::Shutdown)
        {
            Close();
        }
    });
    mRows.clear();
    mScene = 0;
    mPhase = -1;
    const auto current = flow.CurrentRegisteredID();
    auto ids = flow.RegisteredSceneIDs();
    if (current.empty() && flow.CurrentScene()->CanReloadScene())
    {
        ids.insert(ids.begin(), "");
    }
    const auto& paths = flow.CurrentScene()->Paths();
    for (const auto& id : ids)
    {
        Row row{id, id.empty() ? flow.CurrentScene()->GetSceneID() : id, {}};
        if (row.label.empty())
        {
            row.label = Tr("(unnamed)");
        }
        auto collect = [&](const PhaseDesc& doc) {
            for (const auto& [name, phase] : doc.phases)
            {
                row.phases.push_back(name);
            }
        };
        if (id == current)
        {
            mScene = static_cast<int>(mRows.size());
            collect(flow.CurrentScene()->Phases().Desc());
        }
        else if (DefinitionPaths::ValidId(id))
        {
            // 未入場のシーンは生成せず、登録 ID に対応するファイルのみ参照する。
            try
            {
                const auto file = paths.Source(DefinitionPaths::ScenePath(id, DefinitionPaths::SceneFile::Phases));
                if (auto phases = LoadPhases(file))
                {
                    collect(*phases);
                }
            }
            catch (const std::exception& e)
            {
                toy::LogWarn("Scene Selector [%s]: %s", id.c_str(), e.what());
            }
        }
        mRows.push_back(std::move(row));
    }
    mScreen.Show();
    mPanel = gui->RegisterPanel([this, &flow, &viewer] { Draw(flow, viewer); });
}

void SceneSelector::Close()
{
    if (!IsOpen())
    {
        return;
    }
    mEvents.reset();
    mPanel.reset();
    mScreen.Hide();
    mConfirm.reset();
}

void SceneSelector::Draw(GameFlow& flow, const SceneViewer& viewer)
{
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {.5f,.5f});
    ImGui::SetNextWindowSize({380,0}, ImGuiCond_Always);
    bool open = true;
    std::optional<Target> selected;
    const auto registered = flow.CurrentRegisteredID();

    const std::string current = flow.CurrentScene()->GetSceneID();
    if (ImGui::Begin(shortcut::Selector.Title().c_str(), &open, ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextDisabled("%s", Tr("Current scene"));
        ImGui::SameLine();
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", current.empty() ? Tr("(unnamed)") : current.c_str());
        const auto& active = flow.CurrentScene()->Phases().Current();
        if (!active.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("/ %s", active.c_str());
        }
        const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        const bool enter = focused && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                                       ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
        const bool left = focused && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false);
        const bool right = focused && ImGui::IsKeyPressed(ImGuiKey_RightArrow, false);
        const int step = focused ? ImGui::IsKeyPressed(ImGuiKey_DownArrow) - ImGui::IsKeyPressed(ImGuiKey_UpArrow) : 0;
        if (focused)
        {
            ImGui::SetNextFrameWantCaptureKeyboard(true);
        }
        ImGui::Separator();
        ImGui::BeginDisabled(mConfirm.has_value());
        if (mRows.empty())
        {
            ImGui::TextDisabled("%s", Tr("No scenes registered."));
        }
        else
        {
            const bool inPhases = mPhase >= 0;
            const auto& phases = mRows[mScene].phases;
            const int count = static_cast<int>(inPhases ? phases.size() : mRows.size());
            int& cursor = inPhases ? mPhase : mScene;
            if (!mConfirm && step)
            {
                cursor = (cursor + step + count) % count;
            }
            if (inPhases)
            {
                ImGui::Text("%s / %s", mRows[mScene].label.c_str(), Tr("Phases"));
            }
            ImGui::TextDisabled("%s", Tr("Up/Down: Select   Right: Phases   Left: Back   Enter: Start"));
            const float height = ImGui::GetFrameHeightWithSpacing() * std::min(count, 10);
            int drill = -1;
            if (ImGui::BeginListBox(inPhases ? "##phases" : "##scenes", {-1, height + 2 * ImGui::GetStyle().FramePadding.y}))
            {
                for (int i = 0; i < count; ++i)
                {
                    const auto& row = mRows[inPhases ? mScene : i];
                    const auto& name = inPhases ? phases[i] : row.label;
                    const bool more = !inPhases && !row.phases.empty();
                    const float width = more ? ImGui::GetContentRegionAvail().x - ImGui::GetFontSize() * 6.f : 0.f;
                    if (ImGui::Selectable(name.c_str(), cursor == i, 0, {width, ImGui::GetFrameHeight()}) ||
                        (!mConfirm && enter && cursor == i))
                    {
                        selected = Target{row.id, inPhases ? name : ""};
                    }
                    if (cursor == i && (step || ImGui::IsWindowAppearing()))
                    {
                        ImGui::SetScrollHereY();
                    }
                    if (more)
                    {
                        ImGui::SameLine();
                        ImGui::PushID(i);
                        if (ImGui::Button(Label("Phases")) || (!mConfirm && right && cursor == i))
                        {
                            drill = i;
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndListBox();
            }
            if (drill >= 0)
            {
                mScene = drill;
                const auto& row = mRows[mScene];
                const auto it = std::ranges::find(row.phases, active);
                mPhase = row.id == registered && it != row.phases.end() ? int(it - row.phases.begin()) : 0;
            }
            if (inPhases)
            {
                if (ImGui::Button(Label("Back")) || (!mConfirm && left))
                {
                    mPhase = -1;
                }
                ImGui::SameLine();
            }
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(!flow.CurrentScene()->CanReloadScene());
        if (ImGui::Button(Label("Reload Current")))
        {
            selected = Target{registered, {}}; // 未登録なら空 ID で直接再生成する
        }
        ImGui::SetItemTooltip("%s", Tr("Reloads the current scene from the start."));
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button(Label("Close (Esc)")))
        {
            open = false;
        }
        ImGui::SetItemTooltip("%s", Tr("Closes the list without switching scenes."));
        if (!viewer.HasSession())
        {
            mConfirm.reset();
        }
        else if (selected)
        {
            mConfirm = std::exchange(selected, std::nullopt);
            mDiscard = false;
        }
        else if (mConfirm)
        {
            if (left || right || step)
            {
                mDiscard = !mDiscard;
            }
            ImGui::Separator();
            std::string target = mConfirm->scene.empty() ? Tr("this scene") : mConfirm->scene;
            if (!mConfirm->phase.empty())
            {
                target += " / " + mConfirm->phase;
            }
            ImGui::TextWrapped(Tr("Discard unsaved %s edits and open %s?"), shortcut::Editor.name, target.c_str());
            if (ImGui::Selectable(Label("Discard and continue"), mDiscard) || (enter && mDiscard))
            {
                selected = mConfirm;
            }
            if (ImGui::Selectable(Label("Cancel"), !mDiscard) || (enter && !mDiscard))
            {
                mConfirm.reset();
            }
        }
    }
    ImGui::End();
    if (!open)
    {
        Close();
    }
    else if (selected)
    {
        if (!selected->phase.empty())
        {
            flow.RequestPhaseStart(selected->scene, selected->phase);
        }
        else if (selected->scene.empty())
        {
            flow.RequestChange(flow.CurrentScene()->CreateSceneReload());
        }
        else if (selected->scene == registered)
        {
            flow.RequestRestart();
        }
        else
        {
            flow.RequestChange(selected->scene);
        }
    }
}
} // namespace toy::kit::gear
