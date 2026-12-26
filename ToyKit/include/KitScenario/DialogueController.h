#pragma once
#include "KitCore/DefinitionPaths.h"

#include "KitScenario/DialogueShot.h"

namespace toy::kit {

struct DialogueActor
{
    std::string id;
    TargetHandle target;
};

// シーン所有の会話。通常は IScene::CreateDialogue で生成する。
class DialogueController
{
public:
    struct Display
    {
        ScenarioPlayer::Present present;
        std::function<void()> close;
        bool choices = false;
    };

    DialogueController(IScene& scene, DialogueShot& shot, Display display, DefinitionPaths paths);
    DialogueController(const DialogueController&) = delete;
    DialogueController& operator=(const DialogueController&) = delete;

    // false の場合は再生を開始していない。終了通知はカメラ復帰後に一度だけ届く。
    bool Play(const std::string& eventID, DialogueActor first, DialogueActor second,
              ScenarioPlayer::OnEnd finished = {}, const DialogueShotDesc& desc = {});
    bool Supports(const std::string& eventID) const;
    bool IsPlaying() const { return mShot.IsPlaying() || mPlayer.IsWaiting(); }
    void Cancel();

private:
    const ScenarioDesc* FindPlayable(const std::string& eventID) const;
    IScene& mScene;
    DialogueShot& mShot;
    Display mDisplay;
    DefinitionPaths mPaths;
    ScenarioPlayer mPlayer;
};

} // namespace toy::kit
