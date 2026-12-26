#include "Entry.h"
#include "Scenes/RunScene.h"

namespace game_entry::StarRelay {

// ToyKit 版の読み方
// まず ConfigureGame で開始シーンを確認し、Scenes/RunScene.cpp の DefineWorld で配置を追います。
// キャラクターの操作は Scenes/Delivery.cpp、星の回収と勝敗判定は Scenes/RelayScene.h にあります。
Application::Application() : GameApplication("StarRelay", DisplayName)
{
    // 主人公と師匠を作る前に、使える行動と、その行動を切り替える条件を登録します。
    Register<Delivery>();
}

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    // 「Run」を開くたびに、[] から始まる関数が新しい RunScene を作ります。
    flow.RegisterScene(RunScene::SceneID, [] {
        return std::make_unique<RunScene>();
    });
    // ポーズ中の「やり直す」は、同じシーンを作り直す仕組みを利用します。
    flow.EnablePauseMenu({.restart = true});
    // 戻り値で最初に開くシーンを指定します。
    return RunScene::SceneID;
}

} // namespace game_entry::StarRelay
