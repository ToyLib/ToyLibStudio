#pragma once
#include "KitEvent/StandardEvents.h"

#include "KitScene/IScene.h"

namespace onitaiji {

// 序章の会話を再生する。準備に失敗した場合や終了イベントに遷移先がない場合はタイトルに戻る。
class PrologueScene final : public toy::kit::IScene
{
public:
    static constexpr auto SceneID{"Prologue"};
    PrologueScene() : IScene(SceneID) {}

protected:
    // フェーズと GameFlow が処理しなかったイベントだけが届く。通常は GameFlow.json の
    // Scenario.Finished（eventID が Prologue）で Field へ進むため、ここには届かない。
    void OnUnhandledEvent(const toy::kit::Event& event) override
    {
        if (event.name == toy::kit::Events::Scenario::Finished)
        {
            RequestChange("Title");
        }
    }
    void DefineUI() override;
};

} // namespace onitaiji
