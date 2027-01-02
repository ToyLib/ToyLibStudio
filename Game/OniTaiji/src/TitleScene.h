#pragma once

#include "KitScene/IScene.h"
#include "StoryProgress.h"
#include "KitCore/Save/SaveSlot.h"

namespace onitaiji
{

// IScene::ApplyHud が Scenes/Title/HUD.json の hudID から KitGear/HUDs/Title.json を参照する。
// 決定または Start で開く Menus/TitleMenu.json の「次へ進む」が OniTaiji.Started を発行し、
// GameFlow が GameFlow.json の Title の経路に従って Prologue へ進む。
class TitleScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID{"Title"};
    explicit TitleScene(std::shared_ptr<StoryProgress> progress, std::shared_ptr<toy::kit::Inventory> bag)
        : IScene(SceneID), mProgress(std::move(progress)), mBag(std::move(bag)) {}

private:
    std::shared_ptr<StoryProgress> mProgress;

    std::shared_ptr<toy::kit::Inventory> mBag;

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
        RegisterMenuProvider("LoadEntry", []()
        {
            toy::kit::MenuContent content;
            content.entries.push_back({"entry", "記録を読み込む", {}, "記録した場面の最初から再開します。"});
            return content;
        }, [this](const std::string&, const std::string&) -> std::string
        {
            try
            {
                const auto file = toy::kit::SaveDirectory("OniTaiji") / "entry.json";
                if (!std::filesystem::exists(file))
                {
                    return "記録がありません。";
                }
                const auto data = toy::kit::ReadSave(file);
                const auto& scene = data.progress.scene;
                const std::set<std::string> scenes{"Field", "Snow", "Mountain", "Village", "River", "Coast", "Onigashima"};
                StoryProgress progress;
                auto inventory = *mBag;
                if (scenes.contains(scene) && progress.Restore(data.progress) && RestoreItems(data, inventory))
                {
                    std::swap(*mProgress, progress);
                    std::swap(*mBag, inventory);
                    if (RequestChange(scene))
                    {
                        return {};
                    }
                    std::swap(*mProgress, progress);
                    std::swap(*mBag, inventory);
                }
            }
            catch (const std::exception& error)
            {
                toy::LogError("Load failed: %s", error.what());
            }
            return "記録を読み込めませんでした。";
        });
        Hud().BindText("StartHint", [this]
        {
            return "［" + ButtonLabel(toy::InputAction::Confirm) + " / " + ButtonLabel(toy::Button::Start) + "］メニュー";
        });
        Hud().ShowTextWhen("StartHint", [this](auto&)
        {
            return !IsMenuOpen("TitleMenu");
        });
    }
};

} // namespace onitaiji
