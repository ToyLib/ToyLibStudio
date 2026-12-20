#include "../Entry.h"
#include "Toby.h"
#include "Cactoro.h"
#include "ToyLib.h"
#include "FieldScene.h"
#include "TitleScene.h"
#include "StoryScene.h"
#include "PrologueScene.h"
#include "SnowScene.h"
#include <algorithm>

namespace game_entry::OniTaiji {

namespace {
void RegisterHitReceiver(toy::kit::runtime::CharacterRegistry& registry)
{
    registry.binders.emplace_back([](auto&, toy::Application*, toy::kit::Character& body, const auto&) {
        body.SetHitReceiver([](int& hp, const toy::IntParameters& hit) {
            const int amount = hit.GetInt("damage").value_or(0);
            if (amount > 0)
            {
                hp = std::max(0, hp - amount);
            }
        });
        return toy::kit::runtime::CharacterRegistry::Resident{};
    });
}
} // namespace

// 本編と Designer で同じ個体ごとの被弾処理を使う。
Application::Application() : GameApplication("OniTaiji", DisplayName, ProjectMount)
{
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", RegisterHitReceiver);
    Register<onitaiji::Toby>();
    Register<onitaiji::Cactoro>();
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
