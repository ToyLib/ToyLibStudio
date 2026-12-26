#pragma once

#include "GearUI/ImGuiSystem.h"
#include "UI/UIScreen.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace toy::kit { class GameFlow; }

namespace toy::kit::gear {

class SceneViewer;

// F9 の一覧は編集セッションとは別のモーダル画面。開いている間だけフローを購読する。
class SceneSelector final
{
public:
    explicit SceneSelector(toy::Application* app);
    void Open(GameFlow& flow, const SceneViewer& viewer);
    void Close();
    bool IsOpen() const { return bool(mPanel); }

private:
    void Draw(GameFlow& flow, const SceneViewer& viewer);

    toy::UIScreen mScreen;
    ImGuiSystem::PanelHandle mPanel;
    std::shared_ptr<void> mEvents;
    struct Row
    {
        std::string id, label;
        std::vector<std::string> phases;
    };
    struct Target { std::string scene, phase; };
    std::vector<Row> mRows;
    int mScene = 0;
    int mPhase = -1; // -1 はシーン一覧
    std::optional<Target> mConfirm;
    bool mDiscard = false;
};

} // namespace toy::kit::gear
