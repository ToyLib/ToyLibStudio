#pragma once
#include "KitEvent/StandardEvents.h"

#include "KitScene/IScene.h"

namespace onitaiji {

// 配置された Momotaro と Master を演者にして、ナレーションから会話までを再生する。
class PrologueScene final : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Prologue";
    // GameFlow が序章を指定するための ID を返す。
    const char* GetSceneID() const override { return SceneID; }
    // 演出の途中でポーズメニューが開かないようにする。
    bool AllowsPause() const override { return false; }

protected:
    void OnUnhandledEvent(const toy::kit::Event& event) override
    {
        if (event.name == toy::kit::Events::Scenario::Finished) RequestChange("Title");
    }
    void DefineUI() override;
};

} // namespace onitaiji
