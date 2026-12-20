#pragma once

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
    const char* GetSceneID() const override { return SceneID; }

    // タイトル / ストーリー中はポーズメニューを開かない
    bool AllowsPause() const override { return false; }
protected:
    void DefineWorld() override;

private:
    class toy::MessageBoxActor* mMsgActor;
    toy::kit::ScenarioPlayer mScenario;
};

} // namespace onitaiji
