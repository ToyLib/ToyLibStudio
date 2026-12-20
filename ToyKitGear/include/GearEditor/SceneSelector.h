#pragma once

#include "GearUI/ImGuiSystem.h"
#include "UI/UIScreen.h"
#include <memory>
#include <optional>
#include <string>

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
    std::optional<std::string> mConfirmScene;
};

} // namespace toy::kit::gear
