#pragma once

#include "KitScenario/Dialogue/DialogueShot.h"

#include <string_view>

namespace toy {
class OrbitCameraComponent;
}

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
        MessageBoxActor* box{};
    };

    DialogueController(IScene& scene, DialogueShot& shot, Display display);
    DialogueController(const DialogueController&) = delete;
    DialogueController& operator=(const DialogueController&) = delete;

    // false の場合は再生を開始していない。終了通知はカメラ復帰後に一度だけ届く。
    bool Play(const std::string& eventID, DialogueActor first, DialogueActor second,
              ScenarioPlayer::OnEnd finished = {}, const DialogueShotDesc& desc = {});
    // 単独の演者を、台本先頭行のカメラから映す。
    bool PlaySolo(const std::string& eventID, DialogueActor actor);
    // 会話前に追従視点と復帰先を同じ構図にそろえる。演出中は変更しない。
    bool PrepareReturnView(OrbitCameraComponent& orbit, std::string_view eyeMarker, std::string_view targetMarker);
    bool Supports(const std::string& eventID) const;
    bool IsPlaying() const { return mShot.IsPlaying() || mPlayer.IsWaiting(); }
    // 通常会話を優先し、空文字で自動送りの字幕を消す。
    void SetCaption(const std::string& text);
    const std::string& Caption() const { return mCaption; }
    void Cancel();

private:
    const ScenarioDesc* FindPlayable(const std::string& eventID) const;
    IScene& mScene;
    DialogueShot& mShot;
    Display mDisplay;
    std::string mCaption;
    ScenarioPlayer mPlayer;
};

} // namespace toy::kit
