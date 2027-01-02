#include "../Audio/EventSound.h"
#include "../Audio/CombatSound.h"
#include "VillageScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include <array>

namespace onitaiji
{

namespace
{
constexpr float kExploreSeconds{12.f};
constexpr std::array kRoute{"LanternBend", "ShrineSide", "ShrineBack", "RiverPath"};
}

void VillageScene::CheckRiverPath()
{
    // 祠の正面や横で遷移せず、左右どちらから回り込んでも道に入れる。
    const auto* path = FindMarker("RiverPath");
    if (path && toy::kit::NearXZ(mPlayer->GetPosition(), path->position, 3.f))
    {
        EmitSignal("OniTaiji.GoRiver");
    }
}

void VillageScene::DefineWorld()
{
    if (!mDirectStart && mProgress->ReturnedFromIsland())
    {
        SetInitialPhase(mProgress->VillageEntry());
    }
    else if (!mDirectStart && mProgress->ShadowOniDefeated())
    {
        SetInitialPhase("VillageDawn");
    }
    else if (mProgress->CanRevisit())
    {
        mProgress->ArriveHome();
        SetInitialPhase(mProgress->VillageEntry());
    }
    else if (mProgress->SawRiverMemory())
    {
        SetInitialPhase("AskElders");
    }
    for (const auto* role : {"YoungMaster", "Rasetsumaru", "YoungGrandfather", "YoungGrandmother"})
    {
        RegisterCast(role);
    }
    RegisterCast("Grandmother", {}, "FallenGrandmother");
    RegisterCast("SarukichiCompanion", [this](const toy::kit::CharacterDesc& motions)
    {
        mThirdWave.mMonkeyRun = motions.ResolveMotions().chase;
        mThirdWave.mMonkeyIdle = motions.ResolveMotions().idle;
    }, "RunningSarukichi");
    RegisterCast("HisuiCompanion", [this](const toy::kit::CharacterDesc& motions)
    {
        mSecondWave.mGlideClip = motions.ResolveMotions().glide;
        mSecondWave.mLandClip = motions.ResolveMotions().land;
        mSecondWave.mBirdIdle = motions.ResolveMotions().idle;
    }, "FlyingHisui");
    RegisterCast(kDog, [this](const toy::kit::CharacterDesc& motions)
    {
        mRun.mBarkClip = motions.motions.custom.at("bark");
        mRun.mIdleClip = motions.ResolveMotions().idle;
        mRun.mRunClip = motions.ResolveMotions().chase;
    }, "VillageDog");
    RegisterCast("Master", {}, "MasterVision");
    RegisterCast("Master", [this](const toy::kit::CharacterDesc& motions)
    {
        mTeacherWalk = motions.ResolveMotions().chase;
        mTeacherIdle = motions.ResolveMotions().idle;
    }, "ReturningMaster");
    RegisterCast("ShadowOni", {}, "RisingOni");
    OnEnemySpawned("ShadowOni", [this](toy::kit::Character& oni)
    {
        mBossEncounter.Track(oni);
        DressShadowOni(oni);
        LimitToApproach(oni);
        PlayParticle("ShadowBurst", oni.GetPosition());
    });
    OnEnemySpawned("ShadowBeast", [this](toy::kit::Character& beast)
    {
        if (Phases().Current().starts_with("VillageWave3"))
        {
            mThirdWave.mRiftBeasts.Track(beast);
        }
        if (Phases().Current().starts_with("VillageWave"))
        {
            LimitToApproach(beast);
            // 群れが同時に現れるときは先頭の一体だけ鳴らす。
            if (mDefense.mShadowSoundDelay.IsReady())
            {
                sound::kShadowSpawn.PlayAt(GetApp(), beast.GetPosition());
                mDefense.mShadowSoundDelay.Start(.5f);
            }
            PlayParticle("ShadowBurst", beast.GetPosition());
            return;
        }
        if (++mDefense.mBeastCount == 1 && mPlayer)
        {
            toy::kit::FaceTowardPointXZ(*mPlayer, beast.GetPosition());
        }
        const auto& cue = mDefense.mBeastCount == 1 ? sound::kShadowSpawn : sound::kShadowRevive;
        cue.PlayAt(GetApp(), beast.GetPosition());
        mDefense.mShadowFallen = false;
        mTablet.mDropPosition = beast.GetPosition();
        mDefense.mBeast = beast.GetTargetHandle();
        PlayParticle("ShadowBurst", beast.GetPosition());
    });
    ConnectSlot(toy::kit::Events::Character::Died, [this](const toy::kit::Event& event)
    {
        if (event.source.definitionId == "ShadowBeast" && event.source.instanceId == mDefense.mBeast.InstanceId())
        {
            mDefense.mShadowFallen = true;
        }
    });
    SetPhaseScenarioPlayer([this](const std::string& scenario)
    {
        if (scenario == "TrueEnding")
        {
            if (mDeparture.mView)
            {
                HoldCutsceneView(mDeparture.mView);
            }
            if (!Dialogue() || !Dialogue()->PlaySolo(scenario, {"Momotaro", mPlayer->GetTargetHandle()}))
            {
                RequestChange("Title");
            }
            return;
        }
        if (scenario == "FinalLesson" || scenario == "UntilNextTime")
        {
            if (mDeparture.mView)
            {
                HoldCutsceneView(mDeparture.mView);
            }
            const bool morning = scenario == "UntilNextTime";
            const char* partner = morning ? kDog : "ReturningMaster";
            if (!Dialogue() || !Dialogue()->Play(scenario, {partner, PlacedPrefab(partner)},
                {"Momotaro", mPlayer->GetTargetHandle()}, {},
                {.sideDistance = 6.3f, .towardFirst = 0.f, .eyeHeight = 1.65f, .targetHeight = 1.6f}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
                return;
            }
            if (morning)
            {
                mFarewellStarted = true;
            }
            else
            {
                mLessonStarted = true;
            }
            PlayerRuntime()->SetDialogue(true);
            mPlayer->SetDialogueMotionEnabled(true);
            HoldSheathedPose();
            return;
        }
        if (scenario == "VillageWelcome" || scenario == "FriendsAtHome")
        {
            if (mDeparture.mView)
            {
                HoldCutsceneView(mDeparture.mView);
                // 会話終了から次のフェーズまでの間も帰村の画角を復元する。
                mReturnCut.Reset();
            }
            const bool welcome = scenario == "VillageWelcome";
            const auto first = welcome ? mPlayer->GetTargetHandle() : PlacedPrefab("ReturningMaster");
            if (!Dialogue() || !Dialogue()->Play(scenario, {welcome ? "Momotaro" : "ReturningMaster", first},
                {"Grandmother", PlacedPrefab("Grandmother")}, {},
                {.sideDistance = 7.f, .towardFirst = 0.f, .eyeHeight = 3.f, .targetHeight = 1.6f}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
            }
            return;
        }
        if (scenario == "VillageAmbush")
        {
            PlayArrivalDialogue({}, scenario);
            return;
        }
        if (scenario == "BlackTablet")
        {
            if (!Dialogue() || !Dialogue()->Play(scenario, {"Grandfather", PlacedPrefab("Grandfather")},
                                                {"Grandmother", PlacedPrefab("Grandmother")}))
            {
                toy::LogError("Village: cannot play BlackTablet");
                RequestChange("Title");
            }
            return;
        }
        if (scenario == "VillageOath" || scenario == "SealMemory")
        {
            PlayOath(scenario);
            return;
        }
        if (scenario == "VillageThreePeaches" || scenario == "PeachLesson")
        {
            const auto granny = PlacedPrefab("Grandmother");
            if (!granny.Resolve() || !Dialogue() || !Dialogue()->PlaySolo(scenario, {"Grandmother", granny}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
            }
            return;
        }
        const auto handle = PlacedPrefab(kDog);
        auto* dog = dynamic_cast<toy::kit::Character*>(handle.Resolve());
        if (scenario == "InumaruPromise" || scenario == "IslandSeal")
        {
            if (!dog || !mPlayer || !Dialogue() ||
                !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()}, {kDog, handle}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
                return;
            }
            dog->SetDialogueMotionEnabled(true);
            return;
        }
        if (!dog || !Dialogue() || !Dialogue()->PlaySolo(scenario, {kDog, handle}))
        {
            toy::LogError("Village: cannot play %s", scenario.c_str());
            RequestChange("Title");
            return;
        }
        dog->SetDialogueMotionEnabled(true);
        BeginRun(true);
    });
}

void VillageScene::PlayArrivalDialogue(const std::string& cut, const std::string& phaseScenario)
{
    const auto* state = Phases().State();
    const auto scenario = state && !cut.empty() ? state->ScenarioAfterCut(cut) : phaseScenario;
    if (scenario.empty())
    {
        toy::LogError("Village: missing scenario after %s", cut.c_str());
        RequestChange("Title");
        return;
    }
    const auto release = [this](auto& view)
    {
        toy::kit::cutscene::CancelView(*GetApp()->GetCameraManager(), view);
    };
    if (cut == "Sarukichi" || cut == "Hisui")
    {
        release(cut == "Hisui" ? mSecondWave.mView : mThirdWave.mView);
        const auto* guest = cut == "Hisui" ? "FlyingHisui" : "RunningSarukichi";
        if (!mPlayer || !Dialogue() || !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()},
            {guest, PlacedPrefab(guest)}, {}, {.sideDistance = 6.f, .eyeHeight = 2.8f}))
        {
            toy::LogError("Village: cannot play %s", scenario.c_str());
            RequestChange("Title");
        }
        return;
    }
    if (cut == "ShadowOni" || cut == "Vision")
    {
        release(cut == "ShadowOni" ? mBoss.mView : mInvitation.mView);
    }
    if (cut == "Vision")
    {
        const auto vision = PlacedPrefab("MasterVision");
        if (!mPlayer || !vision.Resolve() || !Dialogue() ||
            !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()}, {"MasterVision", vision},
                              {}, {.sideDistance = 6.f, .eyeHeight = 3.f, .targetHeight = 2.f}))
        {
            toy::LogError("Village: cannot play %s", scenario.c_str());
            RequestChange("Title");
        }
        return;
    }
    if (cut == "ShadowOni" || cut.empty())
    {
        const auto dog = PlacedPrefab("VillageGuard");
        if (!mPlayer || !dog.Resolve() || !Dialogue() ||
            !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()}, {"VillageGuard", dog},
                              {}, {.sideDistance = 7.f, .eyeHeight = 3.2f, .targetHeight = 1.8f}))
        {
            toy::LogError("Village: cannot play %s", scenario.c_str());
            RequestChange("Title");
        }
        return;
    }
}

void VillageScene::OnLayoutLoaded()
{
    mDirection = toy::kit::DirectionDocument(Paths(), GetSceneID()).Baseline();
    mThirdWave.mRiftBeasts.Reset();
    mDefense.mDefenders.Clear();
    for (const auto& guardian : kGuardians)
    {
        const auto factory = Companions().find(guardian.companion);
        if (factory == Companions().end())
        {
            toy::LogError("Village: missing companion %s", guardian.companion);
            RequestChange("Title");
            return;
        }
        RegisterCompanion(guardian.companion, [this, spawn = factory->second](const toy::kit::PlacementDesc& item)
        {
            if (!mDefense.mDefenders.Reserve(item, spawn))
            {
                toy::LogError("Village: invalid defender placement %s", item.targetId.c_str());
                RequestChange("Title");
            }
        });
    }
}

void VillageScene::OnCharactersPlaced()
{
    // タイトルから第二幕を始める際に第一幕の所持品を復元する。
    if (bag && !mProgress->SawRiverMemory())
    {
        const int missing = static_cast<int>(kGuardians.size()) - bag->Count("Peach");
        if (missing > 0 && !bag->Add("Peach", missing))
        {
            toy::LogError("Village: cannot restore peaches");
            RequestChange("Title");
            return;
        }
        for (const auto& guardian : kGuardians)
        {
            mProgress->RecordPeach(guardian.id);
        }
    }
    for (const auto* id : kPeaches)
    {
        auto* peach = PlacedActor(id).Resolve();
        auto* mesh = peach ? peach->GetComponent<toy::MeshComponent>() : nullptr;
        if (!mesh)
        {
            toy::LogError("Village: missing peach %s", id);
            RequestChange("Title");
            return;
        }
        mesh->SetVisible(false);
    }
    if (!PrepareSeal())
    {
        RequestChange("Title");
        return;
    }
    auto* stele = PlacedActor("OathStele").Resolve();
    auto* stone = stele ? stele->GetComponent<toy::MeshComponent>() : nullptr;
    if (!stone)
    {
        toy::LogError("Village: missing OathStele");
        RequestChange("Title");
        return;
    }
    mUnseal.mStelePosition = stele->GetPosition();
    stone->SetVisible(false);
    for (const auto* id : {"LittleHorns", "GentleHand", "LittleFingers", "TearDrop", "SwaddledBaby", "PeachLeft", "PeachRight", "CarriedPeach", SupperTableId().c_str(), "RiceBowl", "RasetsumaruBowl", SupperPetalId().c_str()})
    {
        auto* prop = PlacedActor(id).Resolve();
        auto* mesh = prop ? prop->GetComponent<toy::MeshComponent>() : nullptr;
        if (!mesh)
        {
            toy::LogError("Village: missing supper prop %s", id);
            RequestChange("Title");
            return;
        }
        mesh->SetVisible(false);
    }
    PreparePeachLights();
    RestoreVillage();
}

void VillageScene::Update(float dt)
{
    mDefense.mShadowSoundDelay.Update(dt);
    FieldScene::Update(dt);
    if (!mPlayer || mLost || (Dialogue() && Dialogue()->IsPlaying()))
    {
        return;
    }
    if (Phases().Current().starts_with("VillageReturn"))
    {
        UpdateWelcome(dt);
        return;
    }
    if (mDeparture.mDawn.Playing())
    {
        mDeparture.mDawn.Update(dt, *GetApp()->GetCameraManager(), mDeparture.mView);
    }
    if (Phases().Current() == "VillageCoastRoad" && InCoastExit())
    {
        // 出口へ入った瞬間の視点を暗転まで保つ。
        SetCutsceneActive(true);
        EmitSignal("OniTaiji.LeaveVillage");
        return;
    }
    if (Phases().Current() == "VillageDeparture")
    {
        UpdateDeparture(dt);
        return;
    }
    if (mCrest.mCut.Playing() || (!mCrest.mCut.Started() && Phases().Current() == "OldPromise"))
    {
        UpdateCrestView(dt);
        return;
    }
    if (Phases().Current() == "PeachPowers" && !mProgress->PeachPowersUnlocked())
    {
        mProgress->UnlockPeachPowers();
        sound::kResonance.Play(GetApp());
        PlayParticle("PeachLife", mPlayer->GetPosition());
    }
    if (mSearch.mRecovery.Playing())
    {
        UpdateRecovery(dt);
        return;
    }
    if (auto* beast = mDefense.mBeast.Resolve(); beast && !beast->IsDefeated())
    {
        mTablet.mDropPosition = beast->GetPosition();
    }
    if (Phases().Current() == "RevisitLands")
    {
        mProgress->UnlockRevisits();
        return;
    }
    if (Phases().Current() == "IslandSeal")
    {
        auto* dog = PlacedPrefab(kDog).Resolve();
        const auto* spot = FindMarker("PromiseRight");
        const auto* island = FindMarker("IslandHorizon");
        if (dog && spot && island)
        {
            dog->SetPosition(spot->position);
            toy::kit::FaceTowardPointXZ(*dog, island->position);
        }
        return;
    }
    if (Phases().Current() == "EldersSilent")
    {
        if (!mTremor.mSilence.Started())
        {
            mTremor.mSilence.Wait(2.f);
        }
        if (mTremor.mSilence.Update(dt, *GetApp()->GetCameraManager(), mTremor.mView))
        {
            EmitSignal("OniTaiji.Tremor");
        }
        return;
    }
    if (Phases().Current() == "PillarRises")
    {
        UpdateTremor(dt);
        return;
    }
    if (Phases().Current() == "VillageWave1" && !mDefense.mWaveReady)
    {
        PrepareFirstWave();
        return;
    }
    if (Phases().Current() == "FirstWaveCleared")
    {
        UpdateHisuiArrival(dt);
        return;
    }
    if (Phases().Current() == "SecondWaveCleared")
    {
        UpdateSarukichiArrival(dt);
        return;
    }
    if (Phases().Current() == "ShadowOniDefeated" || Phases().Current() == "VisionFades" ||
        Phases().Current() == "ActEnd")
    {
        UpdateInvitation(dt);
        return;
    }
    if (Phases().Current() == "ThirdWaveCleared" || Phases().Current() == "VillageWaveBoss")
    {
        UpdateShadowOni(dt);
        return;
    }
    if (Phases().Current().starts_with("VillageWave3"))
    {
        UpdateThirdWave();
        return;
    }
    if (Phases().Current().starts_with("VillageWave2"))
    {
        UpdateSecondWave();
        return;
    }
    if (Phases().Current() == "AfterSealMemory" && mOath.mView)
    {
        mOath.mCut.Update(dt, *GetApp()->GetCameraManager(), mOath.mView);
        mProgress->RecordSealMemory();
        // 木札は村のどこでも使えるため、襲撃前に祠の前へ集合する。
        const auto center = FindMarker("FindGrandmother")->position;
        mPlayer->SetPosition(center + Vector3(-2.f, 0, 2.f));
        if (auto* dog = PlacedPrefab("VillageGuard").Resolve())
        {
            dog->SetPosition(center + Vector3(2.f, 0, 2.f));
        }
        // 木札を使ったときの視点に戻さず、暗転明けから参道側で三人を捉える。
        FrameGrandmother();
        return;
    }
    if (Phases().Current() == "BlackTablet" || (Phases().Current() == "GrandmotherHealed" && mTablet.mView))
    {
        UpdateTablet(dt);
        return;
    }
    if (Phases().Current() == "SealPurified" && mDefense.mShadowFallen)
    {
        if (!mTablet.mClear.Started())
        {
            mTablet.mClear.Wait(.8f);
        }
        if (mTablet.mClear.Update(dt, *GetApp()->GetCameraManager(), mTablet.mView))
        {
            EmitSignal("OniTaiji.ShadowCleared");
        }
        return;
    }
    if (Phases().Current() == "PromiseKept")
    {
        UpdateMist(dt);
    }
    else if (Phases().Current() == "ShadowBattle" && mDefense.mDefenders.Pending("VillageGuard"))
    {
        JoinBattle();
        if (PartyMembers().size() < 2)
        {
            toy::LogError("Village: failed to spawn Inumaru");
            RequestChange("Title");
            return;
        }
    }
    else if (Phases().Current() == "ShadowBattle")
    {
        if (mProgress->PeachPowersUnlocked())
        {
            EmitSignal("OniTaiji.PowersKnown");
        }
        else if (mDefense.mBeastCount >= 2 && mDefense.mBeast.Resolve() && mDefense.mBeast.Resolve()->IsActive())
        {
            EmitSignal("OniTaiji.ShadowReturned");
        }
    }
    else if (Phases().Current() == "Dusk" && mDefense.mDarkRows < 0)
    {
        SetLanterns(0);
    }
    else if (Phases().Current() == "AfterOath" && mOath.mView)
    {
        mOath.mCut.Update(dt, *GetApp()->GetCameraManager(), mOath.mView);
        // 石碑を左右どちらから調べても、犬丸が桃太郎と重ならない側に立つ。
        const auto* spot = FindMarker(mPlayer->GetPosition().x > 0.f ? "PromiseLeft" : "PromiseRight");
        auto* dog = PlacedPrefab(kDog).Resolve();
        if (!spot || !dog)
        {
            toy::LogError("Village: missing Inumaru or promise marker");
            RequestChange("Title");
            return;
        }
        dog->SetPosition(spot->position);
        toy::kit::FaceTowardPointXZ(*dog, mPlayer->GetPosition());
    }
    else if (Phases().Current() == "OldFriends")
    {
        UpdateNight(dt);
    }
    else if (Phases().Current() == "Unseal")
    {
        UpdateUnseal(dt);
    }
    else if (Phases().Current() == "HomeAgain")
    {
        if (!mRun.mExplore.Started())
        {
            mRun.mExplore.Wait(kExploreSeconds);
        }
        if (mRun.mExplore.Update(dt, *GetApp()->GetCameraManager(), mRun.mView))
        {
            EmitSignal("OniTaiji.Dusk");
        }
    }
    else if (Phases().Current() == "BeyondShrine")
    {
        CheckRiverPath();
    }
    else if (Phases().Current() == "InumaruRun")
    {
        UpdateRun(dt);
    }
}

void VillageScene::BeginRun(bool bark)
{
    auto* dog = dynamic_cast<toy::kit::Character*>(PlacedPrefab(kDog).Resolve());
    auto* camera = GetApp()->GetCameraManager();
    if (!dog)
    {
        RequestChange("Title");
        return;
    }
    if (bark)
    {
        mRun.mRoute.Do([this, dog]()
        {
            dog->PlayAnimationOnce(mRun.mBarkClip);
            sound::kBark.Play(GetApp());
        }).WaitUntil([this]() { return Phases().Current() == "InumaruRun"; });
    }
    auto from = dog->GetPosition();
    mRun.mRoute.Do([this, dog]() { dog->CrossFadeAnimation(mRun.mRunClip, .12f); });
    mRun.mRoute.Shot(Vector3(0, 5.6f, std::max(-12.f, from.z + 7.f)), from + Vector3::UnitY, 0.f);
    for (const auto* id : kRoute)
    {
        const auto* marker = FindMarker(id);
        if (!marker)
        {
            RequestChange("Title");
            return;
        }
        const auto to = marker->position;
        mRun.mRoute.Follow((to - from).Length() / 6.f, [dog, from, to](float t)
        {
            toy::kit::FaceTowardPointXZ(*dog, to);
            dog->SetPosition(Vector3::Lerp(from, to, t));
            const auto focus = dog->GetPosition() + Vector3::UnitY;
            return std::pair{Vector3(0, 5.6f, std::max(-12.f, focus.z + 7.f)), focus};
        });
        from = to;
    }
    mRun.mRoute.ReturnView(.65f);
    mRun.mRoute.Update(0.f, *camera, mRun.mView);
}

void VillageScene::UpdateRun(float dt)
{
    if (!mRun.mRoute.Started())
    {
        BeginRun(false);
    }
    if (mRun.mRoute.Update(dt, *GetApp()->GetCameraManager(), mRun.mView))
    {
        EmitSignal("OniTaiji.BeyondShrine");
    }
}

void VillageScene::UnloadScene()
{
    auto& camera = *GetApp()->GetCameraManager();
    mMist.mCut.Cancel(camera, mMist.mView);
    mTremor.mSilence.Reset();
    mTremor.mCut.Cancel(camera, mTremor.mView);
    mSecondWave.mCut.Cancel(camera, mSecondWave.mView);
    mThirdWave.mCut.Cancel(camera, mThirdWave.mView);
    mBoss.mCut.Cancel(camera, mBoss.mView);
    mInvitation.mCut.Cancel(camera, mInvitation.mView);
    mInvitation.mFade.Reset();
    mTablet.mCut.Cancel(camera, mTablet.mView);
    mTablet.mClear.Reset();
    mOath.mCut.Cancel(camera, mOath.mView);
    mSearch.mRecovery.Cancel(camera, mSearch.mView);
    mCrest.mCut.Cancel(camera, mCrest.mView);
    mNight.mCut.Cancel(camera, mNight.mView);
    mUnseal.mCut.Cancel(camera, mUnseal.mView);
    mRun.mRoute.Cancel(camera, mRun.mView);
    mRun.mExplore.Reset();
    mDeparture.mDawn.Cancel(camera, mDeparture.mView);
    mReturnCut.Reset();
    mSupper.Reset();
    FieldScene::UnloadScene();
}

} // namespace onitaiji
