#pragma once

#include "../Gameplay/Difficulty.h"
#include "../Actors/OnitaijiPlayer.h"
#include "ToyKit.h"
#include "KitScene/SceneDesc.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 各フィールドでプレイヤーの生成・入力と難易度設定を共有する。
class FieldSceneBase : public toy::kit::IScene
{
protected:
    toy::TextSpriteComponent* CreateHudText(const std::string& id, const toy::UIRect& fallback, toy::kit::HudBindings::Visible visible = {});
    toy::TextSpriteComponent* CreateClock();
    void RegisterMaster(const std::string& eventID);
    void DefineUI() override;
    void SpawnCharacters() override;
    void ConfigureRuntime(toy::kit::runtime::CharacterRegistry&) override;
    void ConfigureEnemySpawner(toy::kit::SpawnerDesc& desc) override;

    toy::kit::Character* mPlayer = nullptr; // SetPlayer でシーンに登録した本体

    toy::TextSpriteComponent* mTextComp = nullptr;
    toy::ConfirmDialogActor* mConfirm = nullptr;

    MagicObserver mMagic;

private:
    std::optional<Difficulty> mDifficulty;
};

} // namespace onitaiji
