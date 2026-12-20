#pragma once

#include "Difficulty.h"
#include "Toby.h"
#include "ToyKit.h"
#include "KitScene/SceneDesc.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 各フィールドでプレイヤーの生成・入力と難易度設定を共有する。
class FieldSceneBase : public toy::kit::IScene
{
protected:
    // HUD の配置 ID と、配置が未指定の場合に使う矩形を文字表示に結び付ける。
    toy::TextSpriteComponent* CreateHudText(const std::string& id, const toy::UIRect& fallback, toy::kit::HudBindings::Visible visible = {});
    // 各フィールドの Update から時刻を書き込む表示先を作る。
    toy::TextSpriteComponent* CreateClock();
    // 師匠に話しかけたときに開始するシナリオを指定する。
    void RegisterMaster(const std::string& eventID);
    // 両フィールドで共用するゲージ、時計、会話、移動確認の UI を作る。
    void DefineUI() override;
    // 操作する Toby を生成し、死亡をシーンの終了条件に結び付ける。
    void SpawnCharacters() override;
    // キャラクター生成前に C++ と Lua の Behavior を利用可能にする。
    void ConfigureRuntime(toy::kit::runtime::CharacterRegistry&) override;
    // 配置された敵の出現設定にシーン共通の難易度を反映する。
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
