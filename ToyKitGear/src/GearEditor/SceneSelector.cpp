#include "GearEditor/SceneSelector.h"
#include "GearEditor/SceneViewer.h"
#include "Input/ToolShortcuts.h"
#include "KitCore/GameFlow.h"
#include <imgui.h>
#include <algorithm>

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
        ImGui::TextDisabled("Current scene");
        ImGui::SameLine();
        ImGui::TextColored({.4f,.86f,.8f,1}, "%s", current.empty() ? "(unnamed)" : current.c_str());
        ImGui::Separator();
        if (ids.empty())
        {
            ImGui::TextDisabled("No scenes registered.");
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
        if (ImGui::Button("Reload Current"))
        {
            selected = registered; // 未登録なら空 ID で直接再生成する
        }
        ImGui::SetItemTooltip("現在のシーンを最初から読み直します。");
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Close (Esc)"))
        {
            open = false;
        }
        ImGui::SetItemTooltip("シーンを切り替えずに一覧を閉じます。");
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
            ImGui::TextWrapped("Discard unsaved %s edits and open %s?", shortcut::Editor.name,
                               mConfirmScene->empty() ? "this scene" : mConfirmScene->c_str());
            if (ImGui::Button("Discard and continue"))
            {
                selected = mConfirmScene;
            }
            ImGui::SetItemTooltip("エディタの未保存の変更を破棄してシーンを開きます。");
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                mConfirmScene.reset();
            }
            ImGui::SetItemTooltip("切り替えを取り消し、編集中の内容を保持します。");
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
