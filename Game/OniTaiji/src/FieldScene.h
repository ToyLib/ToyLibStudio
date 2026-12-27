#pragma once

#include "ToyKit.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 各フィールドでプレイヤーの生成・入力を共有する。
class FieldScene : public toy::kit::IScene
{
public:
    explicit FieldScene(std::string id = "Field", std::shared_ptr<toy::kit::Inventory> inventory = {})
        : IScene(std::move(id)), bag(std::move(inventory))
    {
        if (bag) BindInventory(bag);
    }
    void ProcessInput(const toy::InputState& input) override;
    void Update(float deltaTime) override;

private:
    struct PendingUse
    {
        std::string menu, id, label;
        bool magic = false;
    };
    PendingUse pendingUse;
    std::shared_ptr<toy::kit::Inventory> bag;
    void DefineUI() override;
    std::string MemberName(const toy::kit::Character& member) const;

protected:
    // 両フィールドで共用するゲージ、操作案内、会話の UI を作る。
    void UnloadScene() override;
    // 配置で指定された戦闘可能なプレイヤーを生成する。
    void SpawnCharacters() override;
    toy::kit::Character* mPlayer = nullptr; // 本体の寿命はシーン側のランタイムが管理する。
};

} // namespace onitaiji
