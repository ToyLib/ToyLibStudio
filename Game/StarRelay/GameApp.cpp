#include "Entry.h"
#include "Scenes/RunScene.h"

namespace game_entry::StarRelay {

// Designer と API 生成ツールがゲーム開始前に登録処理を見つけるための入口。
namespace {
const bool linked = Application::LinkCharacters<Application>("StarRelay");
}

Application::Application() : GameApplication("StarRelay", DisplayName)
{
    Register<Delivery>();
}

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    // 「Run」という ID でシーンを登録します。実際のゲームの処理は Scenes/RunScene.cpp にあります。
    flow.RegisterScene<RunScene>();
    // ポーズ中の「やり直す」は、同じシーンを作り直す仕組みを利用します。
    flow.EnablePauseMenu({.restart = true});
    // 戻り値で最初に開くシーンを指定します。
    return RunScene::SceneID;
}

} // namespace game_entry::StarRelay
