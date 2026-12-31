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
    RegisterCast("SarukichiCompanion", [this](const toy::kit::MotionDesc& motions)
    {
        mThirdWave.mMonkeyRun = motions.chase;
        mThirdWave.mMonkeyIdle = motions.idle;
    }, "RunningSarukichi");
    RegisterCast("HisuiCompanion", [this](const toy::kit::MotionDesc& motions)
    {
        mSecondWave.mGlideClip = motions.custom.at("glide");
        mSecondWave.mLandClip = motions.custom.at("land");
        mSecondWave.mBirdIdle = motions.idle;
    }, "FlyingHisui");
    RegisterCast(kDog, [this](const toy::kit::MotionDesc& motions)
    {
        mRun.mBarkClip = motions.custom.at("bark");
        mRun.mIdleClip = motions.idle;
        mRun.mRunClip = motions.chase;
    }, "VillageDog");
    RegisterCast("Master", {}, "MasterVision");
    RegisterCast("Master", [this](const toy::kit::MotionDesc& motions)
    {
        mTeacherWalk = motions.chase;
        mTeacherIdle = motions.idle;
    }, "ReturningMaster");
    RegisterCast("ShadowOni", {}, "RisingOni");
    OnEnemySpawned("ShadowOni", [this](toy::kit::Character& oni)
    {
        TrackBoss(oni);
        DressShadowOni(oni);
        LimitToApproach(oni);
        PlayParticle("ShadowBurst", oni.GetPosition());
    });
    OnEnemySpawned("ShadowBeast", [this](toy::kit::Character& beast)
    {
        if (Phases().Current().starts_with("VillageWave3"))
        {
            std::erase_if(mThirdWave.mRiftBeasts, [](const auto& handle)
            {
                return !handle.Resolve() || handle.Resolve()->IsDefeated();
            });
            mThirdWave.mRiftBeasts.push_back(beast.GetTargetHandle());
        }
        if (Phases().Current().starts_with("VillageWave"))
        {
            LimitToApproach(beast);
            // 群れが同時に現れるときは先頭の一体だけ鳴らす。
            if (mDefense.mShadowSoundDelay <= 0.f)
            {
                sound::kShadowSpawn.PlayAt(GetApp(), beast.GetPosition());
                mDefense.mShadowSoundDelay = .5f;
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
                GetApp()->GetCameraManager()->CancelTemporaryView(mDeparture.mView);
                mDeparture.mView = 0;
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
                GetApp()->GetCameraManager()->CancelTemporaryView(mDeparture.mView);
                mDeparture.mView = 0;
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
                GetApp()->GetCameraManager()->CancelTemporaryView(mDeparture.mView);
                mDeparture.mView = 0;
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
        if (scenario == "SarukichiArrives" || scenario == "HisuiArrives")
        {
            auto& view = scenario == "HisuiArrives" ? mSecondWave.mView : mThirdWave.mView;
            if (view)
            {
                GetApp()->GetCameraManager()->CancelTemporaryView(view);
                view = 0;
            }
            const auto* guest = scenario == "HisuiArrives" ? "FlyingHisui" : "RunningSarukichi";
            if (!mPlayer || !Dialogue() || !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()},
                {guest, PlacedPrefab(guest)}, {}, {.sideDistance = 6.f, .eyeHeight = 2.8f}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
            }
            return;
        }
        if (scenario == "ShadowOniRises" || scenario == "MasterInvitation")
        {
            auto& view = scenario == "ShadowOniRises" ? mBoss.mView : mInvitation.mView;
            if (view)
            {
                GetApp()->GetCameraManager()->CancelTemporaryView(view);
                view = 0;
            }
        }
        if (scenario == "MasterInvitation")
        {
            const auto vision = PlacedPrefab("MasterVision");
            if (!mPlayer || !vision.Resolve() || !Dialogue() ||
                !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()}, {"MasterVision", vision},
                                  {}, {.sideDistance = 6.f, .eyeHeight = 3.f, .targetHeight = 2.f}))
            {
                toy::LogError("Village: cannot play MasterInvitation");
                RequestChange("Title");
            }
            return;
        }
        if (scenario == "VillageAmbush" || scenario == "ShadowOniRises")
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
        dog->PlayAnimationOnce(mRun.mBarkClip);
        sound::kBark.Play(GetApp());
    });
}

void VillageScene::OnLayoutLoaded()
{
    const auto monkey = Companions().find("SarukichiCompanion");
    if (monkey == Companions().end())
    {
        toy::LogError("Village: missing Sarukichi companion");
        RequestChange("Title");
        return;
    }
    RegisterCompanion("SarukichiCompanion", [this, spawn = monkey->second](const toy::kit::PlacementDesc& item)
    {
        mThirdWave.mJoinSarukichi = [spawn, item]() { spawn(item); };
        mDefense.mDefenderSpawns[item.targetId] = mThirdWave.mJoinSarukichi;
    });
    const auto bird = Companions().find("HisuiCompanion");
    if (bird == Companions().end())
    {
        toy::LogError("Village: missing Hisui companion");
        RequestChange("Title");
        return;
    }
    RegisterCompanion("HisuiCompanion", [this, spawn = bird->second](const toy::kit::PlacementDesc& item)
    {
        mSecondWave.mJoinHisui = [spawn, item]() { spawn(item); };
        mDefense.mDefenderSpawns[item.targetId] = mSecondWave.mJoinHisui;
    });
    // 同じ犬丸の定義から、演者が退場した後にだけ戦闘用の仲間を生成する。
    const auto it = Companions().find(kDog);
    if (it == Companions().end())
    {
        toy::LogError("Village: missing Inumaru companion");
        RequestChange("Title");
        return;
    }
    RegisterCompanion(kDog, [this, spawn = it->second](const toy::kit::PlacementDesc& item)
    {
        mDefense.mDefenderSpawns[item.targetId] = [spawn, item]() { spawn(item); };
        mDefense.mJoinBattle = [this, spawn, placement = item]() mutable
        {
            placement.position = mDefense.mGuardPosition;
            spawn(placement);
        };
    });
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
    for (const auto* id : {"LittleHorns", "GentleHand", "LittleFingers", "TearDrop", "SwaddledBaby", "PeachLeft", "PeachRight", "CarriedPeach", "SupperTable", "RiceBowl", "RasetsumaruBowl", "SupperPetal"})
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
    if (mDefense.mShadowSoundDelay > 0.f)
    {
        mDefense.mShadowSoundDelay -= dt;
    }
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
    if (Phases().Current() == "VillageDeparture")
    {
        UpdateDeparture(dt);
        return;
    }
    if (mCrest.mView || (!mCrest.mShown && Phases().Current() == "OldPromise"))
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
    if (mSearch.mRecoveryTime)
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
        mTremor.mSilenceTime += dt;
        if (mTremor.mSilenceTime >= 2.f)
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
        GetApp()->GetCameraManager()->CancelTemporaryView(mOath.mView);
        mOath.mView = 0;
        sound::kMemoryExit.Play(GetApp());
        ShowOath(false);
        mProgress->RecordSealMemory();
        // 木札は村のどこでも使えるため、襲撃前に祠の前へ集合する。
        const auto center = FindMarker("FindGrandmother")->position;
        mPlayer->SetPosition(center + Vector3(-2.f, 0, 2.f));
        if (auto* dog = PlacedPrefab("VillageGuard").Resolve())
        {
            dog->SetPosition(center + Vector3(2.f, 0, 2.f));
        }
        return;
    }
    if (Phases().Current() == "BlackTablet" || (Phases().Current() == "GrandmotherHealed" && mTablet.mView))
    {
        UpdateTablet(dt);
        return;
    }
    if (Phases().Current() == "SealPurified" && mDefense.mShadowFallen)
    {
        mTablet.mElapsed += dt;
        if (mTablet.mElapsed >= .8f)
        {
            EmitSignal("OniTaiji.ShadowCleared");
        }
        return;
    }
    if (Phases().Current() == "PromiseKept")
    {
        UpdateMist(dt);
    }
    else if (Phases().Current() == "ShadowBattle" && mDefense.mJoinBattle)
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
        GetApp()->GetCameraManager()->CancelTemporaryView(mOath.mView);
        mOath.mView = 0;
        sound::kMemoryExit.Play(GetApp());
        ShowOath(false);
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
        mRun.mWalkTime += dt;
        if (mRun.mWalkTime >= kExploreSeconds)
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

void VillageScene::UpdateRun(float dt)
{
    auto* dog = PlacedPrefab(kDog).Resolve();
    auto* camera = GetApp()->GetCameraManager();
    if (!dog)
    {
        RequestChange("Title");
        return;
    }
    if (mRun.mWaypoint == kRoute.size())
    {
        const auto state = camera->UpdateTemporaryView(mRun.mView, dt);
        if (state == toy::CameraManager::ViewState::Restored || state == toy::CameraManager::ViewState::Inactive)
        {
            mRun.mView = 0;
            EmitSignal("OniTaiji.BeyondShrine");
        }
        return;
    }

    const auto* marker = FindMarker(kRoute[mRun.mWaypoint]);
    if (!marker)
    {
        toy::LogError("Village: missing marker %s", kRoute[mRun.mWaypoint]);
        RequestChange("Title");
        return;
    }
    // 石灯籠の内側を抜け、祠の右手から裏へ。最後は屋根の陰に隠れる。
    constexpr float kRunSpeed{6.f};
    const auto origin = dog->GetPosition();
    const auto delta = marker->position - origin;
    const float distance = delta.Length();
    const float step = kRunSpeed * dt;
    toy::kit::FaceTowardPointXZ(*dog, marker->position);
    dog->SetPosition(distance <= step ? marker->position : origin + delta * (step / distance));
    const auto focus = dog->GetPosition() + Vector3(0, 1, 0);
    const Vector3 eye(0, 5.6f, std::max(-12.f, focus.z + 7.f));
    if (!mRun.mView)
    {
        dog->CrossFadeAnimation(mRun.mRunClip, .12f);
        mRun.mView = camera->BeginTemporaryView(eye, focus, 0.f);
    }
    else
    {
        camera->RetargetTemporaryView(mRun.mView, eye, focus, 0.f);
    }
    camera->UpdateTemporaryView(mRun.mView, dt);
    if (distance <= step)
    {
        ++mRun.mWaypoint;
        if (mRun.mWaypoint == kRoute.size())
        {
            camera->ReturnTemporaryView(mRun.mView, .65f);
        }
    }
}

void VillageScene::UnloadScene()
{
    for (const auto view : {mDeparture.mView, mCrest.mView, mRun.mView, mNight.mView, mUnseal.mView, mOath.mView,
                            mTablet.mView, mMist.mView, mTremor.mView, mSecondWave.mView,
                            mThirdWave.mView, mBoss.mView, mInvitation.mView})
    {
        if (view)
        {
            GetApp()->GetCameraManager()->CancelTemporaryView(view);
        }
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
