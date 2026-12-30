#pragma once
#include "KitEvent/StandardEvents.h"

#include "KitScene/IScene.h"

namespace onitaiji
{

// 序章と終幕は配置済みの演者と固定カメラで会話を進める。
class StoryScene : public toy::kit::IScene
{
protected:
    using IScene::IScene;

    void OnUnhandledEvent(const toy::kit::Event& event) override
    {
        if (event.name == toy::kit::Events::Scenario::Finished)
        {
            RequestChange("Title");
        }
    }
    void DefineUI() override;
};

class PrologueScene final : public StoryScene
{
public:
    static constexpr auto SceneID{"Prologue"};
    PrologueScene() : StoryScene(SceneID) {}
};

class EndingScene final : public StoryScene
{
public:
    static constexpr auto SceneID{"Ending"};
    EndingScene() : StoryScene(SceneID) {}

protected:
    void DefineWorld() override;
    void Update(float deltaTime) override;

private:
    void UpdateActEnd(float deltaTime);
    float mActEndTime{};
    toy::SpriteComponent* mBackdrop{};
    float mBlackoutTime{};
    float mNightTime{};
    bool mNightReady{};
};

} // namespace onitaiji
