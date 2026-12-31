#pragma once

#include "../Field/FieldScene.h"
#include "KitParty/PartyDeployment.h"
#include "KitEncounter/EnemyWave.h"
#include "KitGameplay/Cooldown.h"
#include "KitCutscene/ShotSequence.h"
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

    bool AllowsPause() const override;
    void Update(float dt) override;
    void ProcessInput(const toy::InputState& input) override;

private:
    static constexpr auto kDog{"InumaruCompanion"};
    static constexpr std::array kPeaches{"FieldGlow", "SnowGlow", "MountainGlow"};

    struct PhaseControl
    {
        bool blockInput{};
        bool blockPause{};
        bool travel{};
        bool battle{};
        PeachSlots peaches{};
    };
    PhaseControl Controls() const;

    struct InvitationState
    {
        std::uint64_t mView{};
        bool mInvitationReady{};
        toy::kit::cutscene::Cutscene mCut;
        toy::kit::cutscene::Cutscene mFade;
    };
    InvitationState mInvitation{};

    struct BossState
    {
        std::uint64_t mView{};
        toy::kit::cutscene::Cutscene mCut;
        bool mBossReady{};
    };
    BossState mBoss{};

    struct ThirdWaveState
    {
        std::uint64_t mView{};
        toy::kit::EnemyWave mRiftBeasts;
        toy::kit::cutscene::Cutscene mCut;
        int mMonkeyRun{}, mMonkeyIdle{};
        bool mThirdReady{};
    };
    ThirdWaveState mThirdWave{};

    struct SecondWaveState
    {
        std::uint64_t mView{};
        toy::kit::cutscene::Cutscene mCut;
        int mGlideClip{}, mLandClip{}, mBirdIdle{};
        toy::ActorHandle mPackMist;
        bool mSecondReady{};
    };
    SecondWaveState mSecondWave{};

    struct DefenseState
    {
        toy::kit::PartyDeployment mDefenders;
        bool mWaveReady{};
        Vector3 mGuardPosition{};
        int mDarkRows{-1};
        bool mShadowFallen{};
        int mBeastCount{};
        toy::kit::Cooldown mShadowSoundDelay;
        toy::kit::TargetHandle mBeast;
    };
    DefenseState mDefense{};

    struct SearchState
    {
        toy::kit::cutscene::Cutscene mRecovery;
        std::uint64_t mView{};
        std::array<toy::ActorHandle, 4> mClueLights{};
    };
    SearchState mSearch{};

    struct TremorState
    {
        std::uint64_t mView{};
        toy::ActorHandle mPillar;
        toy::kit::cutscene::Cutscene mSilence;
        toy::kit::cutscene::Cutscene mCut;
    };
    TremorState mTremor{};

    struct MistState
    {
        std::uint64_t mView{};
        toy::ActorHandle mActor{};
        toy::kit::cutscene::Cutscene mCut;
    };
    MistState mMist{};

    struct TabletState
    {
        toy::kit::cutscene::Cutscene mCut;
        std::uint64_t mView{};
        toy::ActorHandle mActor{};
        Vector3 mDropPosition{0, 0, -9.5f};
        toy::kit::cutscene::Cutscene mClear;
        float mBobTime{};
    };
    TabletState mTablet{};

    struct OathState
    {
        toy::kit::cutscene::Cutscene mCut;
        std::uint64_t mView{};
        toy::ActorHandle mMemoryLight;
    };
    OathState mOath{};

    struct CrestState
    {
        toy::kit::cutscene::Cutscene mCut;
        std::uint64_t mView{};
    };
    CrestState mCrest{};

    struct UnsealState
    {
        toy::kit::cutscene::Cutscene mCut;
        std::uint64_t mView{};
        Vector3 mStelePosition{};
    };
    UnsealState mUnseal{};

    struct NightState
    {
        toy::kit::cutscene::Cutscene mCut;
        std::uint64_t mView{};
    };
    NightState mNight{};

    struct RunState
    {
        std::uint64_t mView{};
        toy::kit::cutscene::Cutscene mExplore;
        toy::kit::cutscene::Cutscene mRoute;
        int mBarkClip{};
        int mIdleClip{};
        int mRunClip{};
    };
    RunState mRun{};

    void RestoreVillage();
    void RestoreDawn();
    void UpdateWelcome(float dt);
    void UpdateSupper(float dt);
    void UpdatePorch(float dt);
    void UpdateMorning(float dt);
    void UpdatePeachHome(float dt, bool restoring = false);
    void UpdateNewborn(float dt);
    void UpdateFinale(float dt);
    std::string FinaleLine() const;
    void AppendReturnShots(const std::map<std::string, toy::kit::cutscene::Cutscene::Action>& actions = {});
    void BeginCredits();
    void SampleCredits(int index, float t);
    toy::SpriteComponent* mCurtain{};
    void SetCurtain(float alpha, Vector3 color);
    void UpdateSpring(float dt);
    struct Spring
    {
        std::size_t mShot{};
        float mProgress{};
        toy::ActorHandle mChild{};
        std::array<toy::ActorHandle, 2> mFeet{};
        toy::ActorHandle mTray{};
        std::array<toy::ActorHandle, 2> mCups{};
        std::array<toy::ActorHandle, 30> mPetals{};
    };
    Spring mSpring{};
    void ClearCreditSet();
    toy::Actor* AddScenery(const std::string& path, Vector3 position, float scale = 1.f);
    struct Credits
    {
        int mShot{-1};
        std::vector<toy::ActorHandle> mSet{};
        toy::ActorHandle mMoving{};
        toy::TextSpriteComponent* mRole{};
        toy::TextSpriteComponent* mName{};
    };
    Credits mCredits{};
    int mTeacherWalk{};
    int mTeacherIdle{};
    bool mMorningReady{};
    bool mFarewellStarted{};
    toy::kit::DirectionDesc mDirection;
    toy::kit::cutscene::Cutscene mReturnCut;
    void BeginSendoff(toy::kit::Character* bird, toy::kit::Character* monkey, toy::kit::Character* dog);
    bool mWalkReady{};
    void CheckRiverPath();
    toy::ActorHandle mPorchLamp{};
    Vector3 mHousePosition{};
    float mHouseScale{1.f};
    void HoldSheathedPose();
    bool mPorchReady{};
    bool mLessonStarted{};
    toy::ActorHandle mSteam{};
    const std::string& SupperTableId() const { return mDirection.cuts.at("Supper").origin; }
    const std::string& SupperPetalId() const { return mDirection.cuts.at("Supper").parallel.at("Petal").target; }
    void BeginSupper();
    toy::kit::cutscene::Cutscene mSupper;
    std::string mSupperLine;
    void ReceiveDumplings();
    bool NearCoastRoad() const;
    void UpdateDeparture(float dt);
    struct DepartureState
    {
        bool mReceived{};
        toy::kit::cutscene::Cutscene mDawn;
        toy::kit::cutscene::Cutscene mExit;
        std::uint64_t mView{};
    };
    DepartureState mDeparture{};
    void RestoreSilentVillage();
    void PrepareFirstWave();
    void UpdateHisuiArrival(float dt);
    void UpdateSecondWave();
    void UpdateSarukichiArrival(float dt);
    void JoinDefenders();
    void RestoreDefenders();
    void UpdateThirdWave();
    void PlayIslandRumble();
    void UpdateShadowOni(float dt);
    void UpdateInvitation(float dt);
    void DressShadowOni(toy::kit::Character& oni);
    void SetRiftVisible(bool visible);
    PeachSlots PhasePeaches() const override;
    bool UseSealPower(toy::Button button) override;
    bool CanTravel() const override;
    bool IsBattlePhase() const override;
    bool PurifyRift();
    bool RevealPack();
    static constexpr float kPackRadius{4.5f};
    Vector3 PackCenter() const;
    void LimitToApproach(toy::kit::Prefab& actor);
    bool NearGrandmother();
    void FrameGrandmother();
    void BeginRecovery();
    void UpdateRecovery(float dt);
    std::optional<std::size_t> NearbyClue();
    std::string SearchObjective();
    void InspectClue(std::size_t index);
    void PreparePeachLights();
    bool LightShrine(bool opened);
    void HoldOath();
    bool StartMist();
    void JoinBattle();
    void OnLayoutLoaded() override;
    void UpdateMist(float dt);
    void UpdateTremor(float dt);
    void ShowPillar(float rise);
    void OnSealPurified() override;
    void SetLanterns(int darkRows);
    void CreateTablet();
    void InspectTablet();
    void UpdateTablet(float dt);
    bool NearTablet() const;
    void OnCharactersPlaced() override;
    void DefineWorld() override;
    void PlayArrivalDialogue(const std::string& cut, const std::string& phaseScenario = {});
    void UnloadScene() override;
    void BeginRun(bool bark);
    void UpdateRun(float dt);
    void UpdateNight(float dt);
    void UpdateCrestView(float dt);
    void UpdateUnseal(float dt);
    void PlayOath(const std::string& scenario);
    void ShowOath(bool past);
    void BindObjectiveText() override;
};

} // namespace onitaiji
