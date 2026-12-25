#include "GearUI/Theme.h"
#include "GearEditor/SceneSelector.h"
#include "GearEditor/SceneViewer.h"
#include "Input/ToolShortcuts.h"
#include "KitCore/GameFlow.h"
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
    mConfirmScene.reset();
}

void SceneSelector::Draw(GameFlow& flow, const SceneViewer& viewer)
{
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {.5f,.5f});
    ImGui::SetNextWindowSize({380,0}, ImGuiCond_Always);
    bool open = true;
    std::optional<std::string> selected;
    const auto registered = flow.CurrentRegisteredID();
    const auto ids = flow.RegisteredSceneIDs();
    const std::string current = registered.empty() ? flow.CurrentScene()->GetSceneID() : registered;
    if (ImGui::Begin(shortcut::Selector.Title().c_str(), &open, ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextDisabled("%s", Tr("Current scene"));
        ImGui::SameLine();
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%s", current.empty() ? Tr("(unnamed)") : current.c_str());
        ImGui::Separator();
        if (ids.empty())
        {
            ImGui::TextDisabled("%s", Tr("No scenes registered."));
        }
        else if (ImGui::BeginListBox("##scenes", {-1, ImGui::GetTextLineHeightWithSpacing() *
                                                              float(std::min<size_t>(ids.size(), 10)) + 2 * ImGui::GetStyle().FramePadding.y}))
        {
            for (const auto& id : ids)
            {
                const bool active = registered == id;
                ImGui::BeginDisabled(active);
                if (ImGui::Selectable(id.c_str(), active))
                {
                    selected = id;
                }
                ImGui::EndDisabled();
            }
            ImGui::EndListBox();
        }
        ImGui::BeginDisabled(!flow.CurrentScene()->CanReload());
        if (ImGui::Button(Label("Reload Current")))
        {
            selected = registered; // 未登録なら空 ID で直接再生成する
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
            mConfirmScene.reset();
        }
        else if (selected)
        {
            mConfirmScene = selected;
            selected.reset();
        }
        if (mConfirmScene)
        {
            ImGui::Separator();
            ImGui::TextWrapped(Tr("Discard unsaved %s edits and open %s?"), shortcut::Editor.name,
                               mConfirmScene->empty() ? Tr("this scene") : mConfirmScene->c_str());
            if (ImGui::Button(Label("Discard and continue")))
            {
                selected = mConfirmScene;
            }
            ImGui::SetItemTooltip("%s", Tr("Discards unsaved editor changes and opens the scene."));
            ImGui::SameLine();
            if (ImGui::Button(Label("Cancel")))
            {
                mConfirmScene.reset();
            }
            ImGui::SetItemTooltip("%s", Tr("Cancels the switch and keeps your edits."));
        }
    }
    ImGui::End();
    if (!open)
    {
        Close();
    }
    else if (selected)
    {
        if (selected->empty())
        {
            flow.RequestChange(flow.CurrentScene()->CreateReload());
        }
        else if (*selected == registered)
        {
            flow.RequestRestart();
        }
        else
        {
            flow.RequestChange(*selected);
        }
    }
}
} // namespace toy::kit::gear
