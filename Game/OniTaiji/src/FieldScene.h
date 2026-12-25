#pragma once

#include "ToyKit.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 各フィールドでプレイヤーの生成・入力を共有する。
class FieldScene : public toy::kit::IScene
{
public:
    explicit FieldScene(std::string id = "Field") : mSceneId(std::move(id)) {}
    const char* GetSceneID() const override { return mSceneId.c_str(); }
    void Update(float deltaTime) override;

protected:
    // 両フィールドで共用するゲージ、操作案内、会話の UI を作る。
    void DefineUI() override;
    void UnloadScene() override;
    // 配置で指定された戦闘可能なプレイヤーを生成する。
    void SpawnCharacters() override;
    toy::kit::Character* mPlayer = nullptr; // 本体の寿命はシーン側のランタイムが管理する。

private:
    std::string mSceneId;
};

} // namespace onitaiji
