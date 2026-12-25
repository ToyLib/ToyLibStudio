#include "../Entry.h"
#include "Momotaro.h"
#include "Cactoro.h"
#include "ToyLib.h"
#include "FieldScene.h"
#include "TitleScene.h"
#include "StoryScene.h"
#include "PrologueScene.h"
#include "SnowScene.h"
#include "CharacterStatus.h"

namespace game_entry::OniTaiji {

namespace {
void RegisterStatus(toy::kit::runtime::CharacterRegistry& registry)
{
    registry.status = {onitaiji::ReadStatus, onitaiji::InitializeStatus};
}
} // namespace

// 本編と Designer で同じ個体ごとの被弾処理を使う。
Application::Application() : GameApplication("OniTaiji", DisplayName, ProjectMount)
{
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", RegisterStatus);
    Register<onitaiji::Momotaro>();
    Register<onitaiji::Cactoro>();
}

// 草原と雪原を含む全シーンを登録し、ポーズメニューからの戻り先をタイトルにする。
std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    // ここでは生成可能なシーンを登録する。登録順は再生順に影響しない。
    // KitGear/GameFlow.json の各ルートが、現在の SceneID と イベント から遷移先を選ぶ。
    flow.GetEventRegistry().Register({"Cactoro.Arrived", "帰還した", toy::kit::EventScope::Self});
    flow.GetEventRegistry().Register({"OniTaiji.Started", "ゲームを開始した"});
    flow.GetEventRegistry().Register({"OniTaiji.GoField", "草原への移動を選んだ"});
    flow.GetEventRegistry().Register({"OniTaiji.GoSnow", "雪原への移動を選んだ"});
    flow.RegisterScene<onitaiji::TitleScene>();
    flow.RegisterScene<onitaiji::StoryScene>();
    flow.RegisterScene<onitaiji::PrologueScene>();
    flow.RegisterScene<onitaiji::FieldScene>();
    flow.RegisterScene<onitaiji::SnowScene>();

    // ポーズメニュー（Start で開閉。Scene ごとの項目は IScene::GetPauseMenuItems）
    flow.EnablePauseMenu({.titleScene = onitaiji::TitleScene::SceneID});
    return {}; // 初期シーンと イベント の遷移先は KitGear/GameFlow.json で定義。
}

} // namespace game_entry::OniTaiji
