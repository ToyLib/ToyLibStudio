#include "PrologueScene.h"
#include "TitleScene.h"

namespace onitaiji {

void PrologueScene::DefineUI()
{
    // IScene::InitScene が NPC の配置後、HUD の適用前に呼ぶ。SetupStagedDialogue は
    // KitGear/Scenes/Prologue/Layout.json の staging から演者と固定カメラを決める。
    const auto returnToTitle = [this] { RequestChange(TitleScene::SceneID); };
    // 実際の再生は IScene::Tick が担当する。Scenes/Prologue/Phases.json の Opening で
    // PhaseStart の待ち時間が過ぎると、Scenarios/Prologue.json の台本が渡される。
    // 準備に失敗したときはここで、再生開始に失敗したときはコールバックでタイトルへ戻す。
    if (!SetupStagedDialogue(returnToTitle))
    {
        returnToTitle();
    }
}

} // namespace onitaiji
