#include "Input/ToolShortcuts.h"
#include "KitCore/GameFlow.h"
#include "KitStudio/StudioPaths.h"
#include <imgui.h>
#include <algorithm>

namespace toy::kit {

//=============================================================================
// 開発用シーン選択
//  シーン切り替えの予約中は開かない。UIStack でゲームを一時停止し、選択画面は ImGui で描画する。
//=============================================================================
void GameFlow::ToggleSceneSelector()
{
    if (IsSceneSelectorOpen())
    {
        CloseSceneSelector();
        return;
    }
    auto* gui = ImGuiSystem::Get(*mApp);
    if (!gui || !mApp->IsDeveloperMode() || !mCurrentScene || mState != FlowState::Running || mPendingScene ||
        !StudioPaths::IsManaged(*mApp->GetAssetManager()))
    {
        return;
    }
    if (!mSelector)
    {
        mSelector = std::make_unique<UIScreen>(mApp);
        mSelector->SetModal(true);
        mSelector->SetTransition({.duration = 0.f});
        mSelector->SetPausesGame(true);
    }
    mSelector->Show();
    mSelectorPanel = gui->RegisterPanel([this] { DrawSceneSelector(); });
}

void GameFlow::CloseSceneSelector()
{
    if (!IsSceneSelectorOpen())
    {
        return;
    }
    mSelectorPanel.reset();
    mSelector->Hide();
    mConfirmScene.reset();
}

void GameFlow::DrawSceneSelector()
{
    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {.5f,.5f});
    ImGui::SetNextWindowSize({380,0}, ImGuiCond_Always);
    bool open = true;
    std::optional<std::string> selected;
    const auto& registered = mCurrentScene->mRegisteredID;
    const std::string current = registered.empty() ? mCurrentScene->GetSceneID() : registered;
    if (ImGui::Begin(shortcut::Selector.Title().c_str(), &open, ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::TextDisabled("Current scene");
        ImGui::SameLine();
        ImGui::TextColored({.4f,.86f,.8f,1}, "%s", current.empty() ? "(unnamed)" : current.c_str());
        ImGui::Separator();
        if (mScenes.empty())
        {
            ImGui::TextDisabled("No scenes registered.");
        }
        else if (ImGui::BeginListBox("##scenes", {-1, ImGui::GetTextLineHeightWithSpacing() *
                                                              float(std::min<size_t>(mScenes.size(), 10)) + 2 * ImGui::GetStyle().FramePadding.y}))
        {
            for (const auto& entry : mScenes)
            {
                const bool active = current == entry.id;
                ImGui::BeginDisabled(active);
                if (ImGui::Selectable(entry.id.c_str(), active))
                {
                    selected = entry.id;
                }
                ImGui::EndDisabled();
            }
            ImGui::EndListBox();
        }
        ImGui::BeginDisabled(!mCurrentScene->CanEditorReload());
        if (ImGui::Button("Reload Current"))
        {
            selected = current;
        }
        ImGui::SetItemTooltip("現在のシーンを最初から読み直します。");
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Close (Esc)"))
        {
            open = false;
        }
        ImGui::SetItemTooltip("シーンを切り替えずに一覧を閉じます。");
        if (selected && IsSceneEditorOpen())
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
        CloseSceneSelector();
    }
    else if (selected)
    {
        if (selected == current)
        {
            RequestChange(mCurrentScene->CreateEditorReload());
        }
        else
        {
            RequestChange(*selected);
        }
    }
}
} // namespace toy::kit
