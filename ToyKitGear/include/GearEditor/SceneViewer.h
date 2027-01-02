#pragma once

#include "GearEditor/SceneSelector.h"
#include "UI/UIScreen.h"
#include "GearUI/ImGuiSystem.h"
#include <memory>
#include <functional>

namespace toy::kit { class IScene; class PhaseHistory; }

namespace toy::kit::gear {
struct PhaseJump;

//=============================================================================
// SceneViewer
//  地形・配置の編集中は UIStack でゲームを一時停止する。環境タブは再生中も使用できる。
//  編集中に参照する SceneLayoutDesc はシーンが所有するため、遷移予約の成立時に編集を閉じる。
//=============================================================================
class SceneViewer final : public toy::UIScreen, public ImGuiSystem::SceneEditor
{
public:
    static SceneViewer& Attach(toy::Application& app, GameFlow& flow, std::string stage = {});
    ~SceneViewer() override;

    std::shared_ptr<PhaseHistory> ShowPhaseMonitor();
    std::function<void(const PhaseJump&, const std::shared_ptr<PhaseHistory>&)> onPhaseJump;
    bool HasSession() const { return mSession != nullptr; }

private:
    SceneViewer(toy::Application& app, GameFlow& flow, std::string stage);
    bool Available() const override;
    bool HandleInput(const InputState& input) override;
    void Open(IScene& owner, bool stage = false);
    void Close();

    GameFlow* mFlow;
    std::shared_ptr<void> mEvents;
    enum class SceneEditorTab { Stage, Layout, Environment, Audio, HUD, Menu, Direction, Check };
    void SelectTab(SceneEditorTab tab);
    void SetPaused(bool paused);
    void DrawPanel();
    SceneEditorTab mTab{SceneEditorTab::Layout};
    void DrawMarker();

    SceneSelector mSelector;
    struct Session;
    std::unique_ptr<Session> mSession;
    ImGuiSystem::PanelHandle mPhasePanel;
    ImGuiSystem::PanelHandle mPanel;
    ImGuiSystem::PanelHandle mMarker;
    ImGuiSystem::PanelHandle mEditBorder;
};

} // namespace toy::kit::gear
