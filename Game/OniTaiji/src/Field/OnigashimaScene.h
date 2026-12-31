#pragma once

#include "FieldScene.h"
#include "KitCutscene/Cutscene.h"

namespace onitaiji {

class OnigashimaScene final : public FieldScene
{
public:
    OnigashimaScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene("Onigashima", std::move(items), std::move(progress)) {}

    void Update(float dt) override;

    void ProcessInput(const toy::InputState& input) override;
    bool AllowsPause() const override;

private:
    void DefineWorld() override;
    void UpdateAltar(float dt);
    bool PrepareRupture();
    void ReviveGuardians();
    void RallyGuardians();
    void UpdateCalamity(float dt);
    static bool IsCalamityPhase(std::string_view phase);
    void UpdateTransformation(float dt);
    void UpdateSpirit(float dt, float opacity = 1.f);
    void UpdateHandMark(float dt);
    void UpdateShadowRise(float dt);
    void UpdateMercy(float dt);
    void UpdateFarewell(float dt);
    void UpdateDumpling(float dt);
    void PlaceSpectators();
    void UpdateFinalBattle(float dt);
    void StopAtHalf(toy::kit::Character& boss, const char* signal);
    static void DressShadow(toy::SkeletalMeshComponent& skin);
    toy::kit::cutscene::Cutscene mShadowRise;
    bool mShadowPlaced{};
    Vector3 mShadowTarget{};
    float mMarkTime{};
    float mOfferTime{};
    int mMasterRun{};
    int mMasterIdle{};
    int mInspectArm{};
    Vector3 mMasterStart{};
    Vector3 mMasterBeside{};
    float mSpiritTime{};
    bool NearCore() const;
    void UpdateCore(float dt);
    void UpdateCorePeaches(const Vector3& center, float merge);
    std::string CoreObjective() const;
    Vector3 mCoreStart{};
    float mExposeTime{};
    float mCleanseTime{};
    toy::kit::TargetHandle mArenaBoss;
    std::vector<toy::kit::TargetHandle> mClones;
    toy::kit::cutscene::Cutscene mTransformation;
    int mUnfurlClip{};
    float mDescentTime{};
    Vector3 mCalamityLanding{};
    Vector3 mTransformOrigin{};
    Quaternion mTransformRotation{};
    bool mHasTransformPose{};
    bool NearBonds() const;
    void UpdateRupture(float dt, toy::kit::Character& grandfather);
    float mRuptureTime{};
    Vector3 mRescueStart{};
    Vector3 mSealOrigin{};
    std::string AltarObjective() const;
    float mAltarTime{};
    bool mCaptivePlaced{};
    void OnLayoutLoaded() override;
    void UnloadScene() override;
    void UpdateLanding(float dt);
    Vector3 mMooring{};
    std::array<Vector3, 4> mShore{};
    float mLandingTime{};
    float mRaiseTime{};
    float mSheatheTime{};
    float mReleaseTime{};
    float mDumplingTime{};
    toy::ActorHandle mDumpling{};
    float mFarewellTime{};
    Vector3 mSpiritOrigin{};
    Vector3 mShadowOrigin{};
    bool mChoiceReady{};
    std::uint64_t mIslandView{};
    static bool IsThirdAct(std::string_view phase);
    bool IsBattlePhase() const override;
    PeachSlots PhasePeaches() const override;
    void UpdateIslandTrail(float dt);
    void AssembleOnTrail();
    std::string TrailObjective() const;
    float mScentTimer{};
    float mAmbushTime{};
    std::string mLastPack;
    void UsePeach(const toy::InputState& input) override;
    bool PrepareIslandGate();
    void UpdateIslandGate(float dt);
    bool NearIslandGate() const;
    std::string GateObjective() const;
    Vector3 mDoorOrigin{};
    float mOpeningTime{};
    void OpenGate();
    void AssembleAtGate(bool outsideOnly);

    void OnCharactersPlaced() override;

    void DefineUI() override;

    void SpawnCharacters() override;

    toy::kit::TargetHandle mMaster;
    int mHp{}, mMaxHp{};
    float mDelay{};
    bool mGateOpen{}, mWon{}, mAnnounced{}, mFinished{};
};

} // namespace onitaiji
