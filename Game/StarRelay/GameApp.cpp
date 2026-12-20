#include "Entry.h"
#include "Scenes/RunScene.h"

namespace game_entry::StarRelay {

Application::Application() : GameApplication("StarRelay", DisplayName)
{
    Register<Delivery>();
}

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    // 「Run」という ID でシーンを登録します。実際のゲームの処理は Scenes/RunScene.cpp にあります。
    const auto file = GetAssetManager()->ResolvePath(toy::Mount::Assets, "Defaults.json");
    flow.RegisterScene(RunScene::SceneID, [defaults = toy::kit::LoadProjectDefaults(file)] {
        return std::make_unique<RunScene>(defaults);
    });
    // ポーズ中の「やり直す」は、同じシーンを作り直す仕組みを利用します。
    flow.EnablePauseMenu({.restart = true});
    // 戻り値で最初に開くシーンを指定します。
    return RunScene::SceneID;
}

} // namespace game_entry::StarRelay
