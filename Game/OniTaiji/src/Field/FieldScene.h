#pragma once

#include "ToyKit.h"
#include "../StoryProgress.h"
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
                        std::shared_ptr<StoryProgress> progress = std::make_shared<StoryProgress>())
        : IScene(std::move(id)), bag(std::move(inventory)), mProgress(std::move(progress))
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
    const GuardianDesc* mGuardian{};
    float mGuardianModelScale{1.f};
    std::string TargetUseReason(const PendingUse& request, const toy::kit::Character& target);
    toy::kit::TargetHandle mBossBody;
    std::string mBossId;
    float mMissingTime{};
    bool mDefeated{}, mFinished{};
    void UpdateGuardian(float dt);
    void BindGuardian();
    void BindObjectiveHUD();
    void OnCharactersPlaced() override;
    bool CanUsePeaches() const;
    void UpdatePeachPowers(float dt);
    bool ShowGuardian();
    bool mResonancePending{};
    void StartResonance();
    void RevealSeal(bool visible);
    void BindCommandBar();
    void ReadCommandInput(const toy::InputState& input);
    void UpdateCommandBar();
    class CommandBar* mCommandBar{};
    bool mCommandsBlocked{};
    virtual void BindObjectiveText();
    void DefineWorld() override;
    void CheckObjectives();
    void UpdateStagePeach();
    bool mPeachAnnounced{};
    toy::kit::PlacementDesc mStagePeach{};
    float mPeachNotice{};
    void SkipRecruitmentGreeting();
    bool mGreetingSkipped{};

protected:
    void HideStatus();
    void HoldCutsceneView(std::uint64_t& viewID);
    void BlockCommandInput();
    void PreparePhaseStart(const std::string& phase) override;
    using PeachSlots = std::array<bool, 3>;
    PeachSlots AvailablePeaches() const;
    bool PeachPressed(const toy::InputState& input, toy::Button button) const;
    bool mDirectStart{};
    bool PrepareSeal();
    virtual void OnSealPurified();
    virtual PeachSlots PhasePeaches() const;
    virtual void UsePeach(const toy::InputState& input);
    virtual bool UseSealPower(toy::Button button);
    virtual bool CanTravel() const;
    virtual bool IsBattlePhase() const;
    std::array<float, 3> mCooldowns{};
    float mRevealTime{};
    float mHintTime{};
    std::string mPeachHint;
    bool AllowPhaseProgress() const override { return !mPlayer || !mPlayer->IsDefeated(); }
    bool mGroupFailed{};
    bool mLost{};
    std::optional<toy::kit::Inventory> mSnapshot;
    std::string mRetryPhase;
    void BindBossGauge(std::string phase, std::string name);
    void TrackBoss(toy::kit::Character& boss);
    bool IsBoss(const toy::kit::Event& event) const;
    bool BossMissing(float dt);
    bool BossHasLeft() const;
    std::string MemberName(const toy::kit::Character& member) const;
    std::shared_ptr<toy::kit::Inventory> bag;
    std::shared_ptr<StoryProgress> mProgress;
    void RegisterCast(const std::string& id, std::function<void(const toy::kit::MotionDesc&)> onLoad = {},
                      const std::string& castType = {});
    void OnLayoutLoaded() override;
    void DefineUI() override;
    // フィールドを離れるときにデバッグ描画を消す。
    void UnloadScene() override;
    // 配置で指定された戦闘可能なプレイヤーを生成する。
    void SpawnCharacters() override;
    toy::kit::Character* mPlayer{}; // 本体の寿命はシーン側のランタイムが管理する。
};

} // namespace onitaiji
