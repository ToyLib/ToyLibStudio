#pragma once

#include "KitCore/GameApplication.h"
#include "KitItem/Inventory.h"
#include "StoryProgress.h"

namespace game_entry::OniTaiji {

// Studio と単体起動で共通の入口。作品側の処理は GameApp.cpp から次の順に追える。
//   Application() でキャラクターの機能を登録し、ToyKit の StartProject から ConfigureGame が呼ばれる。
//   KitGear/GameFlow.json の通常経路は Title → Prologue → Field。Field と Snow は FieldScene を共用する。
//   各シーンの初期化順は ToyKit の IScene::InitScene、入力と更新の開始条件は GameFlow::Update を参照。
class Application final : public toy::kit::GameApplication
{
public:
    // Designer が LinkCharacters で登録情報だけを取得する場合もここを通る。
    Application();
    const onitaiji::StoryProgress& Progress() const { return *session.progress; }
    const onitaiji::Guardians& Recruits() const { return Progress().Recruits(); }
    const toy::kit::Inventory& Items() const { return *session.inventory; }

private:
    // シーンの切り替えで破棄されないよう、所持品と Ready 通知の購読を作品側で保持する。
    struct PlaySession
    {
        std::shared_ptr<toy::kit::Inventory> inventory;
        std::shared_ptr<onitaiji::StoryProgress> progress;
        std::shared_ptr<void> sceneEvents;
    } session;

    // シーンとポーズメニューを登録し、初期シーンの選択を GameFlow に委ねる。
    std::string ConfigureGame(toy::kit::GameFlow& flow) override;
};

} // namespace game_entry::OniTaiji
