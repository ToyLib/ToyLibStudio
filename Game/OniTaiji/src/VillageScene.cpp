#include "PeachCommands.h"
#include "EventSound.h"
#include "CombatSound.h"
#include "VillageScene.h"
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

void VillageScene::DefineWorld()
{
    if (mProgress->CanRevisit())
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
        mMonkeyRun = motions.chase;
        mMonkeyIdle = motions.idle;
    }, "RunningSarukichi");
    RegisterCast("HisuiCompanion", [this](const toy::kit::MotionDesc& motions)
    {
        mGlideClip = motions.custom.at("glide");
        mLandClip = motions.custom.at("land");
        mBirdIdle = motions.idle;
    }, "FlyingHisui");
    RegisterCast(kDog, [this](const toy::kit::MotionDesc& motions)
    {
        mBarkClip = motions.custom.at("bark");
        mRunClip = motions.chase;
    }, "VillageDog");
    RegisterCast("Master", {}, "MasterVision");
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
            std::erase_if(mRiftBeasts, [](const auto& handle)
            {
                return !handle.Resolve() || handle.Resolve()->IsDefeated();
            });
            mRiftBeasts.push_back(beast.GetTargetHandle());
        }
        if (Phases().Current().starts_with("VillageWave"))
        {
            LimitToApproach(beast);
            // 群れが同時に現れるときは先頭の一体だけ鳴らす。
            if (mShadowSoundDelay <= 0.f)
            {
                sound::kShadowSpawn.PlayAt(GetApp(), beast.GetPosition());
                mShadowSoundDelay = .5f;
            }
            PlayParticle("ShadowBurst", beast.GetPosition());
            return;
        }
        if (++mBeastCount == 1 && mPlayer)
        {
            toy::kit::FaceTowardPointXZ(*mPlayer, beast.GetPosition());
        }
        const auto& cue = mBeastCount == 1 ? sound::kShadowSpawn : sound::kShadowRevive;
        cue.PlayAt(GetApp(), beast.GetPosition());
        mShadowFallen = false;
        mDropPosition = beast.GetPosition();
        mBeast = beast.GetTargetHandle();
        PlayParticle("ShadowBurst", beast.GetPosition());
    });
    ConnectSlot(toy::kit::Events::Character::Died, [this](const toy::kit::Event& event)
    {
        if (event.source.definitionId == "ShadowBeast" && event.source.instanceId == mBeast.InstanceId())
        {
            mShadowFallen = true;
        }
    });
    SetPhaseScenarioPlayer([this](const std::string& scenario)
    {
        if (scenario == "SarukichiArrives" || scenario == "HisuiArrives")
        {
            if (mNightView)
            {
                GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
                mNightView = 0;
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
        if ((scenario == "ShadowOniRises" || scenario == "MasterInvitation") && mNightView)
        {
            GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
            mNightView = 0;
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
        dog->PlayAnimationOnce(mBarkClip);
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
        mJoinSarukichi = [spawn, item]() { spawn(item); };
        mDefenderSpawns[item.targetId] = mJoinSarukichi;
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
        mJoinHisui = [spawn, item]() { spawn(item); };
        mDefenderSpawns[item.targetId] = mJoinHisui;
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
        mDefenderSpawns[item.targetId] = [spawn, item]() { spawn(item); };
        mJoinBattle = [this, spawn, placement = item]() mutable
        {
            placement.position = mGuardPosition;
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
    mStelePosition = stele->GetPosition();
    stone->SetVisible(false);
    PreparePeachLights();
    RestoreVillage();
}

void VillageScene::ProcessInput(const toy::InputState& input)
{
    const auto blockInput = [this]()
    {
        BlockCommandInput();
        ProcessPlayerInput({}, false);
    };
    const auto& phase = Phases().Current();
    if (mCrestView)
    {
        blockInput();
        return;
    }
    if (phase == "GrandmotherHealed" && (mNightView || PeachPressed(input, kMemoryCommand.button)))
    {
        blockInput();
        if (!mNightView)
        {
            CreateTablet();
            InspectTablet();
        }
        return;
    }
    if (phase == "ShadowOniDefeated" || phase == "VisionFades" || phase == "ActEnd" ||
        phase == "ThirdWaveCleared" || phase == "SecondWaveCleared" || phase == "FirstWaveCleared" ||
        phase == "AfterSealMemory" || phase == "TabletEcho" || phase == "SealMemory" || phase == "SealMemoryFade")
    {
        blockInput();
        return;
    }
    if (mRecoveryTime || (phase == "GrandmotherFound" &&
        PeachPressed(input, kLifeCommand.button)))
    {
        blockInput();
        if (!mRecoveryTime && NearGrandmother())
        {
            BeginRecovery();
        }
        return;
    }
    if (phase == "SilentVillage" && input.Pressed(toy::Button::A) && !input.Down(toy::Button::L2))
    {
        if (const auto clue = NearbyClue())
        {
            blockInput();
            InspectClue(*clue);
            return;
        }
    }
    if (phase == "BlackTablet" && (mNightView || (input.Pressed(toy::Button::A) && NearTablet())))
    {
        blockInput();
        if (!mNightView)
        {
            InspectTablet();
        }
        return;
    }
    if (phase == "EldersSilent" || phase == "PillarRises" || phase == "IslandSeal" ||
        phase == "TabletMemory" || phase == "Dusk" || phase == "InumaruRun" || phase == "OldFriends" || phase == "PeachSecret" ||
        phase == "Unseal" || phase == "TouchStele" || phase == "FourOaths" || phase == "OathBreak" ||
        phase == "AfterOath" || phase == "PromiseKept" || phase == "ShadowWarning")
    {
        blockInput();
        return;
    }
    FieldScene::ProcessInput(input);
}

void VillageScene::Update(float dt)
{
    if (mShadowSoundDelay > 0.f)
    {
        mShadowSoundDelay -= dt;
    }
    FieldScene::Update(dt);
    if (!mPlayer || mLost || (Dialogue() && Dialogue()->IsPlaying()))
    {
        return;
    }
    if (mCrestView || (!mCrestShown && Phases().Current() == "OldPromise"))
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
    if (mRecoveryTime)
    {
        UpdateRecovery(dt);
        return;
    }
    if (auto* beast = mBeast.Resolve(); beast && !beast->IsDefeated())
    {
        mDropPosition = beast->GetPosition();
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
        mSilenceTime += dt;
        if (mSilenceTime >= 2.f)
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
    if (Phases().Current() == "VillageWave1" && !mWaveReady)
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
    if (Phases().Current() == "AfterSealMemory" && mNightView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
        mNightView = 0;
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
    if (Phases().Current() == "BlackTablet" || (Phases().Current() == "GrandmotherHealed" && mNightView))
    {
        UpdateTablet(dt);
        return;
    }
    if (Phases().Current() == "SealPurified" && mShadowFallen)
    {
        mTabletTime += dt;
        if (mTabletTime >= .8f)
        {
            EmitSignal("OniTaiji.ShadowCleared");
        }
        return;
    }
    if (Phases().Current() == "PromiseKept")
    {
        UpdateMist(dt);
    }
    else if (Phases().Current() == "ShadowBattle" && mJoinBattle)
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
        else if (mBeastCount >= 2 && mBeast.Resolve() && mBeast.Resolve()->IsActive())
        {
            EmitSignal("OniTaiji.ShadowReturned");
        }
    }
    else if (Phases().Current() == "Dusk" && mDarkRows < 0)
    {
        SetLanterns(0);
    }
    else if (Phases().Current() == "AfterOath" && mNightView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
        mNightView = 0;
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
        mWalkTime += dt;
        if (mWalkTime >= kExploreSeconds)
        {
            EmitSignal("OniTaiji.Dusk");
        }
    }
    else if (Phases().Current() == "BeyondShrine")
    {
        // 祠の正面や横で遷移せず、左右どちらから回り込んでも道に入れる。
        const auto* path = FindMarker("RiverPath");
        if (path && toy::kit::NearXZ(mPlayer->GetPosition(), path->position, 3.f))
        {
            EmitSignal("OniTaiji.GoRiver");
        }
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
    if (mWaypoint == kRoute.size())
    {
        const auto state = camera->UpdateTemporaryView(mRunView, dt);
        if (state == toy::CameraManager::ViewState::Restored || state == toy::CameraManager::ViewState::Inactive)
        {
            mRunView = 0;
            EmitSignal("OniTaiji.BeyondShrine");
        }
        return;
    }

    const auto* marker = FindMarker(kRoute[mWaypoint]);
    if (!marker)
    {
        toy::LogError("Village: missing marker %s", kRoute[mWaypoint]);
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
    if (!mRunView)
    {
        dog->CrossFadeAnimation(mRunClip, .12f);
        mRunView = camera->BeginTemporaryView(eye, focus, 0.f);
    }
    else
    {
        camera->RetargetTemporaryView(mRunView, eye, focus, 0.f);
    }
    camera->UpdateTemporaryView(mRunView, dt);
    if (distance <= step)
    {
        ++mWaypoint;
        if (mWaypoint == kRoute.size())
        {
            camera->ReturnTemporaryView(mRunView, .65f);
        }
    }
}

void VillageScene::UnloadScene()
{
    if (mCrestView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mCrestView);
    }
    if (mNightView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
    }
    if (mRunView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mRunView);
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
