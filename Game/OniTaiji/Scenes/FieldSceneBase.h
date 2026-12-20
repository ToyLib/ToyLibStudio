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

    toy::kit::Character* mPlayer = nullptr; // 本体の寿命はシーン側のランタイムが管理する。

    toy::TextSpriteComponent* mTextComp = nullptr;
    toy::ConfirmDialogActor* mConfirm = nullptr;

    // 再生成で古いプレイヤーが破棄されたら HUD からも参照できなくなる。
    std::weak_ptr<const toy::kit::runtime::AbilityResource> mMagic;

private:
    // 初めて敵を配置するときに読み込み、同じシーン内の全 Spawner に適用する。
    std::optional<Difficulty> mDifficulty;
};

} // namespace onitaiji
