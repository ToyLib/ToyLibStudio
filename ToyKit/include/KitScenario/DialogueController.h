#pragma once

#include "KitScenario/DialogueShot.h"

namespace toy::kit {

struct DialogueActor
{
    std::string id;
    TargetHandle target;
};

// シーン所有の会話。標準 HUD の DialogueBox を配置すると IScene::Dialogue() で取得できる。
class DialogueController
{
public:
    struct Display
    {
        ScenarioPlayer::Present present;
        std::function<void()> close;
        bool choices{};
    };

    DialogueController(IScene& scene, DialogueShot& shot, Display display);
    DialogueController(const DialogueController&) = delete;
    DialogueController& operator=(const DialogueController&) = delete;

    // false の場合は再生を開始していない。終了通知はカメラ復帰後に一度だけ届く。
    bool Play(const std::string& eventID, DialogueActor first, DialogueActor second,
              ScenarioPlayer::OnEnd finished = {}, const DialogueShotDesc& desc = {});
    // 単独の演者を、台本先頭行のカメラから映す。
    bool PlaySolo(const std::string& eventID, DialogueActor actor);
    bool Supports(const std::string& eventID) const;
    bool IsPlaying() const { return mShot.IsPlaying() || mPlayer.IsWaiting(); }
    void Cancel();

private:
    const ScenarioDesc* FindPlayable(const std::string& eventID) const;
    IScene& mScene;
    DialogueShot& mShot;
    Display mDisplay;
    ScenarioPlayer mPlayer;
};

} // namespace toy::kit
