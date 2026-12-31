#pragma once

#include "FieldScene.h"
#include <array>

namespace onitaiji
{

class VillageScene final : public FieldScene
{
public:
    static constexpr auto SceneID{"Village"};

    VillageScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene(SceneID, std::move(items), std::move(progress))
    {
    }

    bool AllowsPause() const override
    {
        const auto& phase = Phases().Current();
        return !mCrestView && phase != "ShadowOniDefeated" && phase != "VisionFades" && phase != "ActEnd" &&
            phase != "ThirdWaveCleared" && phase != "SecondWaveCleared" && phase != "FirstWaveCleared" && !mRecoveryTime && !(phase == "GrandmotherHealed" && mNightView) &&
            phase != "TabletEcho" && phase != "SealMemory" && phase != "SealMemoryFade" && FieldScene::AllowsPause();
    }
    void Update(float dt) override;
    void ProcessInput(const toy::InputState& input) override;

private:
    static constexpr auto kDog{"InumaruCompanion"};
    static constexpr std::array kPeaches{"FieldGlow", "SnowGlow", "MountainGlow"};
    static constexpr float kSealBreak{3.5f};
    static constexpr float kRiseEnd{kSealBreak + 3.f};
    static constexpr float kReturnView{kRiseEnd + 2.f};

    void RestoreVillage();
    void RestoreSilentVillage();
    void PrepareFirstWave();
    void UpdateHisuiArrival(float dt);
    void UpdateSecondWave();
    void UpdateSarukichiArrival(float dt);
    void JoinDefenders();
    void RestoreDefenders();
    std::map<std::string, std::function<void()>> mDefenderSpawns;
    void UpdateThirdWave();
    void PlayIslandRumble();
    void UpdateShadowOni(float dt);
    void UpdateInvitation(float dt);
    bool mInvitationReady{};
    float mVisionTime{};
    float mFadeTime{};
    void DressShadowOni(toy::kit::Character& oni);
    float mOniTime{};
    bool mBossReady{};
    void SetRiftVisible(bool visible);
    PeachSlots PhasePeaches() const override;
    bool UseSealPower(toy::Button button) override;
    bool CanTravel() const override;
    bool IsBattlePhase() const override;
    bool PurifyRift();
    int RemainingBeasts() const;
    std::function<void()> mJoinSarukichi;
    std::vector<toy::kit::TargetHandle> mRiftBeasts;
    float mArrivalTime{};
    int mMonkeyRun{}, mMonkeyIdle{};
    bool mThirdReady{};
    bool RevealPack();
    static constexpr float kPackRadius{4.5f};
    Vector3 PackCenter() const;
    std::function<void()> mJoinHisui;
    float mFlightTime{};
    int mGlideClip{}, mLandClip{}, mBirdIdle{};
    toy::ActorHandle mPackMist;
    bool mSecondReady{};
    void LimitToApproach(toy::kit::Prefab& actor);
    bool mWaveReady{};
    bool NearGrandmother();
    void FrameGrandmother();
    void BeginRecovery();
    void UpdateRecovery(float dt);
    std::optional<float> mRecoveryTime{};
    std::optional<std::size_t> NearbyClue();
    std::string SearchObjective();
    void InspectClue(std::size_t index);
    std::array<toy::ActorHandle, 4> mClueLights{};
    void PreparePeachLights();
    bool LightShrine(bool opened);
    void HoldOath();
    bool StartMist();
    void JoinBattle();
    void OnLayoutLoaded() override;
    void UpdateMist(float dt);
    void UpdateTremor(float dt);
    void ShowPillar(float rise);
    toy::ActorHandle mPillar;
    float mSilenceTime{};
    float mTremorTime{};
    void OnSealPurified() override;
    toy::ActorHandle mMist;
    void SetLanterns(int darkRows);
    std::function<void()> mJoinBattle;
    Vector3 mGuardPosition{};
    float mMistTime{};
    int mDarkRows{-1};
    void CreateTablet();
    void InspectTablet();
    void UpdateTablet(float dt);
    bool NearTablet() const;
    toy::ActorHandle mMemoryLight;
    toy::ActorHandle mTablet;
    Vector3 mDropPosition{0, 0, -9.5f};
    float mTabletTime{};
    bool mShadowFallen{};
    int mBeastCount{};
    float mShadowSoundDelay{};
    toy::kit::TargetHandle mBeast;
    void OnCharactersPlaced() override;
    void DefineWorld() override;
    void UnloadScene() override;
    void UpdateRun(float dt);
    void UpdateNight(float dt);
    void UpdateCrestView(float dt);
    std::uint64_t mCrestView{};
    float mCrestTime{};
    bool mCrestShown{};
    void UpdateUnseal(float dt);
    void PlayOath(const std::string& scenario);
    void ShowOath(bool past);
    float mUnsealTime{};
    Vector3 mStelePosition{};
    float mNightTime{};
    std::uint64_t mNightView{};
    float mWalkTime{};
    int mBarkClip{};
    int mRunClip{};
    std::size_t mWaypoint{};
    std::uint64_t mRunView{};
    void BindObjectiveText() override;
};

} // namespace onitaiji
