#pragma once

#include "ToyKit.h"
#include "Guardians.h"
#include "KitProjectile/ProjectileEffect.h"
#include "KitScene/SceneLayoutDesc.h"
#include "KitScenario/DialogueController.h"

namespace onitaiji {

// 各フィールドでプレイヤーの生成、入力処理、道具と魔法のメニューを共用する。
class FieldScene : public toy::kit::IScene
{
public:
    // GameFlow::CreateScene から登録 ID が渡される。IScene はこの ID で
    // KitGear/Scenes/Field または KitGear/Scenes/Snow の定義を選ぶ。
    explicit FieldScene(std::string id = "Field", std::shared_ptr<toy::kit::Inventory> inventory = {},
                        std::shared_ptr<Guardians> guardians = std::make_shared<Guardians>())
        : IScene(std::move(id)), bag(std::move(inventory)), mGuardians(std::move(guardians))
    {
        if (bag)
        {
            BindInventory(bag);
            mSnapshot = *bag;
        }
    }
    std::vector<toy::kit::MenuAction> GetPauseMenuItems() override;
    void ProcessInput(const toy::InputState& input) override;
    void Update(float deltaTime) override;

private:
    // 対象選択中は、使用する道具または魔法と、結果を表示する元のメニューを保持する。
    struct PendingUse
    {
        std::string menu, id, label;
        bool magic{};
    };
    PendingUse pendingUse;
    struct Recovery
    {
        toy::kit::TargetHandle target;
        std::unique_ptr<toy::kit::ProjectileEffect> visual;
    };
    std::map<uint64_t, Recovery> mRecoveries;
    void UpdateRecoveries(float deltaTime);
    const GuardianDesc* mGuardian{};
    std::string TargetUseReason(const PendingUse& request, const toy::kit::Character& target);
    toy::kit::TargetHandle mBossBody;
    std::string mBossId;
    float mMissingTime{};
    bool mDefeated{}, mFinished{};
    void UpdateGuardian(float dt);
    void BindGuardian();
    void BindObjectiveHUD();
    void CheckObjectives();
    void SkipRecruitmentGreeting();
    bool mGreetingSkipped{};

protected:
    bool AllowPhaseProgress() const override { return !mPlayer || !mPlayer->IsDefeated(); }
    bool mGroupFailed{};
    bool mLost{};
    std::optional<toy::kit::Inventory> mSnapshot;
    std::string mRetryPhase;
    void TrackBoss(toy::kit::Character& boss);
    bool IsBoss(const toy::kit::Event& event) const;
    bool BossMissing(float dt);
    std::string MemberName(const toy::kit::Character& member) const;
    std::shared_ptr<toy::kit::Inventory> bag;
    std::shared_ptr<Guardians> mGuardians;
    void OnLayoutLoaded() override;
    void DefineUI() override;
    // フィールドを離れるときにデバッグ描画を消す。
    void UnloadScene() override;
    // 配置で指定された戦闘可能なプレイヤーを生成する。
    void SpawnCharacters() override;
    toy::kit::Character* mPlayer{}; // 本体の寿命はシーン側のランタイムが管理する。
};

} // namespace onitaiji
