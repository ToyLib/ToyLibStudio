#pragma once

#include "KitScene/IScene.h"
#include "StoryProgress.h"

namespace onitaiji
{

// IScene::ApplyHud が Scenes/Title/HUD.json の hudID から KitGear/HUDs/Title.json を参照する。
// A または Start で開く Menus/TitleMenu.json の「次へ進む」が OniTaiji.Started を発行し、
// GameFlow が GameFlow.json の Title の経路に従って Prologue へ進む。
class TitleScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID{"Title"};
    explicit TitleScene(std::shared_ptr<StoryProgress> progress)
        : IScene(SceneID), mProgress(std::move(progress)) {}

private:
    std::shared_ptr<StoryProgress> mProgress;

    void DefineWorld() override
    {
        ConnectSlot("OniTaiji.StartActThree", [this](const toy::kit::Event&)
        {
            mProgress->DefeatShadowOni();
        });
    }

protected:
    void DefineUI() override
    {
        Hud().BindText("StartHint", [this]
        {
            return "［" + ButtonLabel(toy::Button::Start) + "］メニュー";
        });
        Hud().ShowTextWhen("StartHint", [this](auto&)
        {
            return !IsMenuOpen("TitleMenu");
        });
    }
};

} // namespace onitaiji
