#pragma once
#include "KitEvent/StandardEvents.h"

#include "KitScene/IScene.h"
#include "KitStudio/AssetReferences.h"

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
    bool ApplyScenarioEnvironment(const std::string& id, float duration = 0.f) override;

private:
    std::optional<toy::kit::DefinitionFiles> mCharacterFiles;
    bool mNightReady{};
    std::optional<int> mRegretClip;
};

} // namespace onitaiji
