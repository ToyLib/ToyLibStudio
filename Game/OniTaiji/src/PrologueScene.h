#pragma once
#include "KitEvent/StandardEvents.h"

#include "KitScene/IScene.h"
#include "KitScenario/DialogueController.h"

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
    // 指定された環境を適用し、ナレーション用の色調を調整する。
    bool ApplyScenarioEnvironment(const std::string& id) override;
    // 台本に登場する二人をレイアウトから生成できるようにする。
    void DefineWorld() override;
    // 演者の配置を確認してから会話用カメラとメッセージ欄を準備する。
    void DefineUI() override;
    // 冒頭の静止時間を計り、台本を一度だけ開始する。
    void Update(float dt) override;

private:
    // 指定した役の生成時に、台本から参照するハンドルを保存する。
    void RegisterCast(const std::string& id, toy::kit::TargetHandle& handle);

    toy::kit::TargetHandle mHero, mMaster;
    toy::kit::DialogueController* mDialogue = nullptr;
    float mIntroSeconds = .8f;
};

} // namespace onitaiji
