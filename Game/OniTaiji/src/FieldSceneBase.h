#pragma once

#include "Difficulty.h"
#include "Momotaro.h"
#include "ToyKit.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 各フィールドでプレイヤーの生成・入力と難易度設定を共有する。
class FieldSceneBase : public toy::kit::IScene
{
protected:
    // 両フィールドで共用するゲージ、操作案内、会話の UI を作る。
    void DefineUI() override;
    // 操作する Momotaro を生成し、死亡をシーンの終了条件に結び付ける。
    void SpawnCharacters() override;
    // 配置された敵の出現設定にシーン共通の難易度を反映する。
    void ConfigureEnemySpawner(toy::kit::SpawnerDesc& desc) override;

    toy::kit::Character* mPlayer = nullptr; // 本体の寿命はシーン側のランタイムが管理する。

    // 再生成で古いプレイヤーが破棄されたら HUD からも参照できなくなる。
    std::weak_ptr<const toy::kit::runtime::AbilityResource> mMagic;

private:
    // 初めて敵を配置するときに読み込み、同じシーン内の全 Spawner に適用する。
    std::optional<Difficulty> mDifficulty;
};

} // namespace onitaiji
