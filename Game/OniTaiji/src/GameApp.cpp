#include "../Entry.h"
#include "Momotaro.h"
#include "InumaruRush.h"
#include "RasetsumaruActions.h"
#include "ToyLib.h"
#include "OnigashimaScene.h"
#include "MountainScene.h"
#include "TitleScene.h"
#include "PrologueScene.h"
#include "KitCharacter/Combat/Health.h"

namespace game_entry::OniTaiji {

namespace {
void RegisterStatus(toy::kit::runtime::CharacterRegistry& registry)
{
    registry.status = {toy::kit::health::ReadStatus, toy::kit::health::InitializeStatus};
}
} // namespace

// 本編と Designer でステータス処理と固有技を共有する。
Application::Application() : GameApplication("OniTaiji", DisplayName, ProjectMount)
{
    // ここでは登録関数を渡す。個体ごとの初期化は ToyKit が CharacterRuntime を構築するときに行う。
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", RegisterStatus);
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", onitaiji::RegisterInumaruRush);
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", onitaiji::RegisterRasetsumaruActions);
    Register<onitaiji::Momotaro>();
}

std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    using namespace toy::kit;
    // StartProject が既定値と作品イベントを登録した後、GameFlow.json を読む前に呼ばれる。
    // KitGear/Items の定義を使って所持品を作り、各 FieldScene に同じインスタンスを渡す。
    session.inventory = std::make_shared<Inventory>(ProjectDefinitions().Items());

    // GameFlow::Update がフェードイン完了時に Ready を通知する。タイトルに戻った時点で所持品を空にする。
    session.sceneEvents = flow.SubscribeSceneEvents([this, &flow](GameFlow::SceneEvent event) {
        if (event != GameFlow::SceneEvent::Ready)
        {
            return;
        }
        if (flow.CurrentRegisteredID() == onitaiji::TitleScene::SceneID)
        {
            session.inventory->Clear();
        }
    });
    // Title と Prologue は専用の型を登録する。StartProject はフローに残った未登録 ID
    // （Field、Snow）を SetDefaultFlowScene の生成関数に渡す。
    flow.RegisterScene<onitaiji::TitleScene>();
    flow.RegisterScene<onitaiji::PrologueScene>();
    flow.RegisterScene("Mountain", [items = session.inventory]
    {
        return std::make_unique<onitaiji::MountainScene>(items);
    });
    flow.RegisterScene("Onigashima", [&flow, items = session.inventory]
    {
        return std::make_unique<onitaiji::OnigashimaScene>(items, flow.CurrentRegisteredID() == "Onigashima");
    });
    SetDefaultFlowScene<onitaiji::FieldScene>(session.inventory);

    // ToyKit のポーズメニューからタイトルへ戻るときの遷移先。フィールドの MainMenu とは別に扱う。
    flow.EnablePauseMenu({.titleScene = onitaiji::TitleScene::SceneID});
    return {}; // 初期シーンと遷移先は KitGear/GameFlow.json に従う。
}

} // namespace game_entry::OniTaiji
