#pragma once

#include "KitScene/IScene.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 配置された Toby と Master を演者にして、ナレーションから会話までを再生する。
class PrologueScene final : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Prologue";
    const char* GetSceneID() const override { return SceneID; }
    bool AllowsPause() const override { return false; }

protected:
    bool ApplyScenarioEnvironment(const std::string& id) override;
    void DefineWorld() override;
    void DefineUI() override;
    void Update(float dt) override;

private:
    void RegisterCast(const std::string& id, toy::kit::TargetHandle& handle);

    toy::kit::TargetHandle mHero, mMaster;
    toy::kit::DialogueController* mDialogue = nullptr;
    float mIntroSeconds = .8f;
};

} // namespace onitaiji
