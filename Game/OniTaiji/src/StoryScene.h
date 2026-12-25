#pragma once
#include "KitEvent/StandardEvents.h"

#include "KitScenario/ScenarioPlayer.h"

#include "KitScene/IScene.h"
#include "ToyLib.h"
#include <iostream>
#include <memory>

namespace onitaiji {

// 固定カメラでキャラクターを映し、Story シナリオの選択肢と会話を再生する。
class StoryScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Story";
    // GameFlow が物語パートを識別する ID を返す。
    const char* GetSceneID() const override { return SceneID; }

    // タイトル / ストーリー中はポーズメニューを開かない
    bool AllowsPause() const override { return false; }
protected:
    void OnUnhandledEvent(const toy::kit::Event& event) override
    {
        if (event.name == toy::kit::Events::Scenario::Finished) RequestChange("Title");
    }
    // 立ち姿のキャラクターと会話 UI を用意し、Story の台本を開始する。
    void DefineWorld() override;

private:
    class toy::MessageBoxActor* mMsgActor;
    toy::kit::ScenarioPlayer mScenario;
};

} // namespace onitaiji
