#include "GameApp.h"
#include "Toby.h"
#include "ToyLib.h"
#include "FieldScene.h"
#include "TitleScene.h"
#include "StoryScene.h"
#include "PrologueScene.h"
#include "SnowScene.h"

namespace game_entry::OniTaiji {

// Designer と API 生成ツールがゲーム開始前に登録処理を見つけるための入口。
namespace {
const bool linked = Application::LinkCharacters<Application>("OniTaiji");
}

// すべてのシーンで共有する Toby の定義を登録する。
Application::Application() : GameApplication("OniTaiji", "Oni Taiji")
{
    Register<onitaiji::Toby>();
}

// 草原と雪原を含む全シーンを登録し、ポーズメニューからの戻り先をタイトルにする。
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
