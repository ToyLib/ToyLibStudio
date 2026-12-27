#include "../Entry.h"
#include "Momotaro.h"
#include "InumaruRush.h"
#include "ToyLib.h"
#include "FieldScene.h"
#include "TitleScene.h"
#include "PrologueScene.h"
#include "KitCharacter/Health.h"

namespace game_entry::OniTaiji {

namespace {
void RegisterStatus(toy::kit::runtime::CharacterRegistry& registry)
{
    registry.status = {toy::kit::health::ReadStatus, toy::kit::health::InitializeStatus};
}
} // namespace

// 本編と Designer で同じ個体ごとの被弾処理を使う。
Application::Application() : GameApplication("OniTaiji", DisplayName, ProjectMount)
{
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", RegisterStatus);
    toy::kit::runtime::CharacterRegistry::AddModule("OniTaiji", onitaiji::RegisterInumaruRush);
    Register<onitaiji::Momotaro>();
}

// 草原と雪原を含む全シーンを登録し、ポーズメニューからの戻り先をタイトルにする。
std::string Application::ConfigureGame(toy::kit::GameFlow& flow)
{
    // ここでは生成可能なシーンを登録する。登録順は再生順に影響しない。
    // KitGear/GameFlow.json の各ルートが、現在の SceneID と イベント から遷移先を選ぶ。
    using namespace toy::kit;
    session.inventory = std::make_shared<Inventory>(LoadItemCatalog(DefinitionPaths(*GetAssetManager())));
    session.sceneEvents = flow.SubscribeSceneEvents([this, &flow](GameFlow::SceneEvent event) {
        if (event != GameFlow::SceneEvent::Ready) return;
        if (flow.CurrentRegisteredID() == onitaiji::TitleScene::SceneID) session.inventory->Clear();
        if (auto* field = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene()))
        {
            field->BindInventory(session.inventory);
            field->RegisterMenuProvider("PlayerInventory", [bag = session.inventory] {
                std::vector<MenuEntry> rows;
                for (const auto& stack : bag->Items())
                {
                    const auto& item = *bag->Catalog().Find(stack.itemId);
                    rows.push_back({item.id, item.name, "× " + std::to_string(stack.count),
                                    item.description, item.icon});
                }
                return rows;
            });
        }
    });
    flow.RegisterScene<onitaiji::TitleScene>();
    flow.RegisterScene<onitaiji::PrologueScene>();
    SetDefaultFlowScene<onitaiji::FieldScene>();

    // ポーズメニュー（Start で開閉。Scene ごとの項目は IScene::GetPauseMenuItems）
    flow.EnablePauseMenu({.titleScene = onitaiji::TitleScene::SceneID});
    return {}; // 初期シーンと イベント の遷移先は KitGear/GameFlow.json で定義。
}

} // namespace game_entry::OniTaiji
