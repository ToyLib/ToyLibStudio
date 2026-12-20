#include "GameApp.h"
#include "ToyLib.h"
#include "Scenes/FieldScene.h"
#include "Scenes/TitleScene.h"
#include "Scenes/StoryScene.h"
#include "Scenes/PrologueScene.h"
#include "Scenes/SnowScene.h"

namespace game_entry::OniTaiji {

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    // ここでは生成可能なシーンを登録する。登録順は再生順に影響しない。
    // Studio/GameFlow.json の各ルートが、現在の SceneID と Signal から遷移先を選ぶ。
    flow.RegisterScene<onitaiji::TitleScene>();
    flow.RegisterScene<onitaiji::StoryScene>();
    flow.RegisterScene<onitaiji::PrologueScene>();
    flow.RegisterScene<onitaiji::FieldScene>();
    flow.RegisterScene<onitaiji::SnowScene>();

    // ポーズメニュー（Start で開閉。Scene ごとの項目は IScene::GetPauseMenuItems）
    flow.EnablePauseMenu({.titleScene = onitaiji::TitleScene::SceneID});
    return {}; // 初期シーンと Signal の遷移先は Studio/GameFlow.json で定義。
}

} // namespace game_entry::OniTaiji
