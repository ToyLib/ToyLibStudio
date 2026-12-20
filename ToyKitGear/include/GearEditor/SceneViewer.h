#pragma once

#include "GearEditor/SceneSelector.h"
#include "UI/UIScreen.h"
#include "GearUI/ImGuiSystem.h"
#include <memory>

namespace toy::kit {

class IScene;

//=============================================================================
// SceneViewer
//  地形・配置の編集中は UIStack でゲームを一時停止する。環境タブは再生中も使用できる。
//  編集中に参照する SceneDesc はシーンが所有するため、切り替え前に GameFlow が Close() を呼ぶ。
//=============================================================================
class SceneViewer final : public toy::UIScreen
{
public:
    static void Attach(toy::Application& app);
    explicit SceneViewer(toy::Application* app);
    ~SceneViewer() override;

    // 開いている間の再呼び出しは無視する。別のシーンを編集するときは先に Close する。
    void Open(IScene& owner, bool stage = false);
    bool HasSession() const { return mSession != nullptr; }
    SceneSelector& Selector() { return mSelector; }
    void Close();

private:
    enum class SceneEditorTab { Stage, Layout, Environment, Audio, HUD };
    void SelectTab(SceneEditorTab tab);
    void SetPaused(bool paused);
    void DrawPanel();
    SceneEditorTab mTab { SceneEditorTab::Layout };
    void DrawMarker();

    SceneSelector mSelector;
    struct Session;
    std::unique_ptr<Session> mSession;
    ImGuiSystem::PanelHandle mPanel;
    ImGuiSystem::PanelHandle mMarker;
    ImGuiSystem::PanelHandle mEditBorder;
};

} // namespace toy::kit
