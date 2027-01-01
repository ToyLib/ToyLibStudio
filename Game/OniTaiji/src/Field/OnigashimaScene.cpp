#include "KitCutscene/ShotSequence.h"
#include "BoatSeats.h"
#include "../MagakageActions.h"
#include "../Audio/CombatSound.h"
#include "Animation/AnimationPlayer.h"
#include "OnigashimaScene.h"
#include "KitUI/HUD/HudWidgets.h"
#include "KitGameplay/MovementUtil.h"
#include "Camera/OrbitCameraComponent.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji {

namespace
{
bool AltarCut(std::string_view phase)
{
    return phase.starts_with("IslandAltarMercy") || phase == "IslandAltarCaptive" || phase == "IslandAltarReveal" ||
        phase == "IslandAltarSilence" || phase == "IslandAltarPromise" || phase == "IslandAltarRupture" ||
        phase == "IslandAltarCalamity" || phase == "IslandAltarTransform" ||
        phase == "IslandAltarCoreExpose" || phase == "IslandAltarCoreCleansing" ||
        phase == "IslandAltarCoreSpirit" || phase == "IslandAltarCoreMark" ||
        phase == "IslandAltarCoreOffer" || phase == "IslandAltarCoreShadowRise" ||
        phase == "IslandAltarCoreShadowReady";
}

bool InsideGate(std::string_view phase)
{
    return phase == "GateReady" || phase == "Duel" || phase == "Victory";
}
}

void OnigashimaScene::OnLayoutLoaded()
{
    FieldScene::OnLayoutLoaded();
    mDirection = toy::kit::DirectionDocument(Paths(), GetSceneID()).Baseline();
    if (!mDirection.battles.contains("Calamity") || !mDirection.battles.contains("MagakageBoss"))
    {
        throw std::runtime_error("Incomplete Onigashima direction");
    }
    if (mProgress->ShadowOniDefeated())
    {
        SetInitialPhase("Landing");
    }
}

bool OnigashimaScene::AllowsPause() const
{
    return Phases().Current() != "Landing" && Phases().Current() != "IslandAmbush" &&
        Phases().Current() != "IslandGateOpening" && !AltarCut(Phases().Current()) && FieldScene::AllowsPause();
}

void OnigashimaScene::ProcessInput(const toy::InputState& input)
{
    if (Phases().Current() == "IslandAltarMercyChoice")
    {
        if (mChoiceReady && input.Pressed(toy::Button::A) && !input.Down(toy::Button::L2))
        {
            EmitSignal("OniTaiji.Sheathe");
        }
        mChoiceReady = !input.Down(toy::Button::A);
    }
    const bool rescue = Phases().Current() == "IslandAltarTruth" && NearBonds() &&
        input.Pressed(toy::Button::A) && !input.Down(toy::Button::L2);
    if (rescue)
    {
        EmitSignal("OniTaiji.UntieGrandfather");
    }
    if (rescue || Phases().Current() == "Landing" || Phases().Current() == "IslandAmbush" ||
        Phases().Current() == "IslandGateOpening" || AltarCut(Phases().Current()))
    {
        BlockCommandInput();
        ProcessPlayerInput({}, false);
        return;
    }
    FieldScene::ProcessInput(input);
}

void OnigashimaScene::UpdateLanding(float dt)
{
    auto* boat = PlacedActor("IslandBoat").Resolve();
    if (!boat)
    {
        return;
    }
    const bool direct = Phases().Current() == "Landed";
    // 犬丸が先に飛び降り、翡翠は低く滑空して浜の上で待つ。
    struct Crossing
    {
        const char* track;
        float height;
        const char* clip;
        const char* rest;
    };
    constexpr std::array kCrossings{
        Crossing{"Hero", 1.8f, "Armature_RPG|jump", "Armature_RPG|standSS"},
        Crossing{"Dog", 1.8f, "Charge", "Idle"},
        Crossing{"Bird", 2.7f, "GlideInPlace", "HoverInPlace"},
        Crossing{"Monkey", 1.8f, "Run", "Idle"}
    };
    const auto& cut = mDirection.cuts.at("Landing");
    const auto riderAt = [&](size_t i) -> toy::kit::Character*
    {
        const auto& target = cut.parallel.at(kCrossings[i].track).target;
        return target == "Player" ? mPlayer : dynamic_cast<toy::kit::Character*>(PlacedPrefab(target).Resolve());
    };
    const auto& approach = cut.shots.at(0);
    const auto& shore = cut.shots.at(1);
    auto* camera = GetApp()->GetCameraManager();
    const bool entered = !direct && mIslandCut.BeginPhase(Phases().Current());
    if (entered)
    {
        std::vector<toy::kit::cutscene::Cutscene> tracks;
        auto& shots = tracks.emplace_back();
        toy::kit::cutscene::StageShot(shots, approach, mMooring);
        shots.Wait(approach.duration);
        toy::kit::cutscene::StageShot(shots, shore, mShore[0]);
        shots.Wait(shore.duration);
        tracks.emplace_back().Wait(cut.cues.at("Wing")).Do([this]() { sound::kWing.Play(GetApp()); });
        tracks.emplace_back().Wait(cut.cues.at("Bark")).Do([this]() { sound::kBark.Play(GetApp()); });
        for (size_t i = 0; i < kCrossings.size(); ++i)
        {
            auto* rider = riderAt(i);
            const auto play = [rider](const char* name)
            {
                if (rider && rider->MotionPlayer())
                {
                    const int clip = rider->MotionPlayer()->Find(name);
                    if (clip >= 0)
                    {
                        rider->CrossFadeAnimation(clip, .12f);
                    }
                }
            };
            const auto crossing = kCrossings[i];
            const auto [start, end] = cut.Interval(crossing.track);
            tracks.emplace_back().Wait(start).Do([play, crossing]() { play(crossing.clip); })
                .Wait(end - start).Do([play, crossing]() { play(crossing.rest); });
        }
        mIslandCut.Parallel(std::move(tracks));
    }
    const bool finished = direct || mIslandCut.Update(dt, *camera, mIslandView);
    const float time = direct ? cut.Duration() : mIslandCut.Elapsed();
    const float remaining = std::max(0.f, 1.f - time / approach.duration);
    const auto origin = mMooring + Vector3(0, .1f * std::sin(time * Math::Pi), 6.f * remaining * remaining);
    boat->SetPosition(origin);
    for (size_t i = 0; i < mShore.size(); ++i)
    {
        auto* rider = riderAt(i);
        if (!rider)
        {
            continue;
        }
        if (entered || finished)
        {
            rider->SetMovable(finished);
            rider->SetCollisionEnabled(finished);
            if (auto* gravity = rider->Gravity())
            {
                gravity->SetTickEnabled(finished);
            }
        }
        const auto& crossing = kCrossings[i];
        const auto [start, end] = cut.Interval(crossing.track);
        const float t = std::clamp((time - start) / (end - start), 0.f, 1.f);
        auto point = Vector3::Lerp(origin + kBoatSeats[i], mShore[i], t);
        point.y += 4.f * t * (1.f - t) * crossing.height;
        rider->SetPosition(point);
        toy::kit::FaceTowardPointXZ(*rider, point - Vector3::UnitZ);
    }
    const auto eye = mShore[0] + toy::kit::cutscene::ShotOffset(shore.eye);
    const auto target = mShore[0] + toy::kit::cutscene::ShotOffset(shore.target);
    if (finished)
    {
        if (auto* orbit = mPlayer->GetOrbitCamera())
        {
            orbit->InheritView(eye, target);
        }
        toy::kit::cutscene::CancelView(*camera, mIslandView);
        ApplyNameBoardDistance(GetSceneLayoutDesc()->nameBoard);
        if (!direct)
        {
            EmitSignal("OniTaiji.Landed");
        }
    }
}

void OnigashimaScene::UnloadScene()
{
    mIslandCut.Cancel(*GetApp()->GetCameraManager(), mIslandView);
    mDescentReady = false;
    mChoiceReady = false;
    mSpiritReady = false;
    mMarkReady = false;
    mClones.Reset();
    mTransformation.Reset();
    mShadowRise.Reset();
    mShadowPlaced = false;
    FieldScene::UnloadScene();
}

void OnigashimaScene::Update(float dt)
{
    FieldScene::Update(dt);
    if (mFinished || !mPlayer || mGroupFailed || mLost)
    {
        return;
    }
    if (Phases().Current() == "Landing")
    {
        UpdateLanding(dt);
        return;
    }
    if (IsThirdAct(Phases().Current()))
    {
        UpdateIslandTrail(dt);
        return;
    }
    if (!mPlayer->IsDefeated())
    {
        if (Phases().Current() == "Arrival" && mPlayer->GetPosition().z <= 21.f)
        {
            EmitSignal("OniTaiji.EnterGate");
        }
        if (InsideGate(Phases().Current()) && !mGateOpen)
        {
            OpenGate();
        }
    }
    const auto& phase = Phases().Current();
    if (phase == "Victory")
    {
        if (mIslandCut.BeginPhase(Phases().Current()))
        {
            mIslandCut.Do([this]()
            {
                mFinished = true;
                if (!Dialogue() || !Dialogue()->Play("OniVictory", {"Momotaro", mPlayer->GetTargetHandle()},
                                                     {"Master", mMaster}))
                {
                    ShowResult({.title = "鬼退治達成", .retry = false, .titleScene = "Title"});
                }
            });
        }
        mIslandCut.Update(dt, *GetApp()->GetCameraManager(), mIslandView);
        return;
    }
    if (phase != "Duel")
    {
        return;
    }
    if (mIslandCut.BeginPhase(Phases().Current()))
    {
        mIslandCut.WaitUntil([this]() { return mBossEncounter.Resolve() || mWon; }).Do([this]()
        {
            AssembleAtGate(true);
            mCheckpoint.Capture(*bag);
        }).WaitUntil([this]() { return mWon; }).Wait(1.5f);
    }
    if (mIslandCut.Update(dt, *GetApp()->GetCameraManager(), mIslandView))
    {
        EmitSignal("OniTaiji.BossDefeated");
    }
    else if (!mWon && mBossEncounter.MissingFor(dt, 2.f))
    {
        mFinished = true;
        ShowResult({.title = "羅刹丸を配置できません", .retry = false, .titleScene = "Title"});
    }
}

void OnigashimaScene::OpenGate()
{
    if (!mProgress->HasAllPeaches() || !bag || bag->Count("Peach") < 3)
    {
        mFinished = true;
        ShowResult({.title = "門を開くには三つの桃が必要です", .retry = false, .titleScene = "Title"});
        return;
    }
    if (SetPlacementActive("OniGate", false))
    {
        mGateOpen = true;
        mRetryPhase = "GateReady";
        mCheckpoint.Capture(*bag);
        return;
    }
    mFinished = true;
    ShowResult({.title = "鬼門を開けません", .titleScene = "Title"});
}

void OnigashimaScene::OnCharactersPlaced()
{
    // 配置完了直後は出現演出中の仲間が PartyMembers にまだ含まれない。
    const auto& phase = Phases().Current();
    if (!PrepareIslandGate() || !PrepareRupture() || !SetPlacementActive("OniAltar", IsThirdAct(phase)))
    {
        toy::LogError("Onigashima: missing gate placement");
        RequestChange("Title");
        return;
    }
    const bool landing = phase == "Landing" || phase == "Landed";
    auto* boat = PlacedActor("IslandBoat").Resolve();
    if (boat)
    {
        if (auto* mesh = boat->GetComponent<toy::MeshComponent>())
        {
            mesh->SetVisible(IsThirdAct(phase));
        }
    }
    if (landing && mPlayer)
    {
        if (!boat)
        {
            RequestChange("Title");
            return;
        }
        mMooring = boat->GetPosition();
        // 翡翠の当たり判定が坂への進路を塞がないよう、右後方で滞空する。
        mShore = {Vector3(0, 0, 88), Vector3(-3, 0, 87), Vector3(2, 0, 89), Vector3(3, 0, 87)};
        for (auto& point : mShore)
        {
            if (!SnapToTop(point))
            {
                toy::LogError("Onigashima: landing point outside terrain");
                RequestChange("Title");
                return;
            }
        }
        mShore[2].y += 2.f;
        mRetryPhase = "Landed";
        if (phase == "Landing")
        {
            ApplyNameBoardDistance({.maxDistance = 1.f});
        }
        UpdateLanding(0.f);
        return;
    }
    if (IsThirdAct(phase) && mPlayer)
    {
        AssembleOnTrail();
        return;
    }
    mRetryPhase = "Arrival";
    if (InsideGate(Phases().Current()) && mPlayer)
    {
        OpenGate();
        AssembleAtGate(false);
    }
}

void OnigashimaScene::AssembleAtGate(bool outsideOnly)
{
    const auto& layout = *GetSceneLayoutDesc();
    const auto gate = std::ranges::find(layout.staticObjects, "OniGate", &toy::kit::PlacementDesc::targetId);
    if (gate == layout.staticObjects.end())
    {
        return;
    }
    // 初戦は門外の仲間だけを呼び寄せる。再挑戦では全員を門内に並べる。
    constexpr float kGateSpacing = 1.95f;
    constexpr float kInsideDistance = 7.f;
    for (const auto& item : layout.companions)
    {
        auto* ally = dynamic_cast<toy::kit::Character*>(PlacedPrefab(item.targetId).Resolve());
        if (!ally || ally->IsDefeated() || (outsideOnly && ally->GetPosition().z < gate->position.z))
        {
            continue;
        }
        Vector3 point = gate->position + Vector3(std::clamp(item.position.x, -kGateSpacing, kGateSpacing),
                                                 0, -kInsideDistance);
        if (SnapToTop(point))
        {
            if (ally->Gravity())
            {
                ally->Gravity()->StopAltitudeControl();
            }
            ally->SetPosition(point);
        }
    }
}

void OnigashimaScene::DefineUI()
{
    FieldScene::DefineUI();
    if (IsThirdAct(Phases().Current()))
    {
        Hud().BindText("Objective", [this] { return TrailObjective(); });
        if (Phases().Current().starts_with("IslandAltarFinal"))
        {
            BindBossGauge(Phases().Current(), "禍影・桃太郎");
        }
        else if (Phases().Current() == "IslandAltarAwakened")
        {
            BindBossGauge("IslandAltarAwakened", "災い・第二形態");
        }
        else if (Phases().Current() == "IslandAltarBattle")
        {
            BindBossGauge("IslandAltarBattle", "災い");
        }
        else
        {
            BindBossGauge("IslandAltarDuel", "師匠");
        }
        return;
    }
    Hud().BindGauge("BossHP", [this](toy::kit::HudGauge& gauge, const Vector3&)
    {
        gauge.SetRatio(mMaxHp > 0 ? float(mHp) / mMaxHp : 0.f);
        for (const auto& member : PartyMembers())
        {
            const auto* body = dynamic_cast<const toy::kit::Character*>(member.Resolve());
            if (body && body->GetInt("OniTaiji.LeapTarget").value_or(0))
            {
                gauge.SetText("羅刹丸　跳び込み！　" + MemberName(*body) + "の足元から離れろ");
                return;
            }
        }
        gauge.SetText("羅刹丸  " + std::to_string(mHp) + " / " + std::to_string(mMaxHp));
    });
    Hud().ShowGaugeWhen("BossHP", [this] { return mMaxHp > 0 && !mWon && !mFinished; });
}

void OnigashimaScene::SpawnCharacters()
{
    using namespace toy::kit;
    FieldScene::SpawnCharacters();
    if (!mPlayer)
    {
        return;
    }
    if (InsideGate(Phases().Current()))
    {
        Vector3 gate(0, 0, 11);
        if (SnapToTop(gate))
        {
            mPlayer->SetPosition(gate);
        }
    }
    if (IsThirdAct(Phases().Current()))
    {
        mPlayer->OnAttackReceived().Connect([this](const AttackReceivedEvent& hit)
        {
            if (Phases().Current().starts_with("IslandAltarFinal") && hit.parameters.GetInt(magakage::kCurse).value_or(0))
            {
                // 既に使用した桃の再使用時間は短縮しない。
                mCooldowns[0] = std::max(mCooldowns[0], 4.f);
                mPeachHint = "呪印を受けた！　草原の桃が封じられた";
                mHintTime = 2.f;
            }
        });
        OnEnemySpawned("Calamity", [this](Character& boss)
        {
            // 変身後の演出だけに引き継ぎ、浄化以降の基準点は動かさない。
            StopAtHealth(boss, mDirection.battles.at("Calamity").TransitionHP(boss.GetStatus()->maxHp), [this](Character& body)
            {
                mTransformOrigin = body.GetPosition();
                mTransformRotation = body.GetRotation();
                mHasTransformPose = true;
                PlayParticle("ShadowBurst", mTransformOrigin, 2.f);
                EmitSignal("OniTaiji.CalamityHalf");
            });
            mBossEncounter.Track(boss);
            BindBossGauge("IslandAltarBattle", "災い");
            toy::kit::FaceTowardPointXZ(boss, mPlayer->GetPosition());
            PlayParticle("ShadowBurst", boss.GetPosition(), 2.f);
        });
        OnEnemySpawned("CalamityAwakened", [this](Character& boss)
        {
            boss.OnDamaged().Connect([this, &boss](const DamageEvent& hit)
            {
                if (hit.remainingHp == 0)
                {
                    mCoreStart = boss.GetPosition() + Vector3(0, 2.9f, 0) + boss.GetForward() * 2.f;
                }
            });
            boss.SetInt("hp", mDirection.battles.at("Calamity").TransitionHP(boss.GetStatus()->maxHp));
            mBossEncounter.Track(boss);
            BindBossGauge("IslandAltarAwakened", "災い・第二形態");
            if (mHasTransformPose)
            {
                boss.SetPosition(mTransformOrigin);
                boss.SetRotation(mTransformRotation);
            }
            else
            {
                toy::kit::FaceTowardPointXZ(boss, mPlayer->GetPosition());
            }
        });
        OnEnemySpawned("MagakageClone", [this](Character& clone)
        {
            mClones.Track(clone);
            if (auto* skin = clone.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>())
            {
                DressShadow(*skin);
                skin->SetContourColor(Vector3(.52f, .16f, .95f));
                skin->SetOpacity(.78f);
            }
            toy::kit::FaceTowardPointXZ(clone, mPlayer->GetPosition());
            PlayParticle("ShadowBurst", clone.GetPosition());
            clone.OnDamaged().Connect([this, &clone](const DamageEvent& hit)
            {
                if (hit.remainingHp == 0)
                {
                    PlayParticle("ShadowBurst", clone.GetPosition());
                }
            });
        });
        OnEnemySpawned("MagakageBoss", [this](Character& boss)
        {
            if (Phases().Current() == "IslandAltarFinalReturn")
            {
                boss.SetInt("hp", mDirection.battles.at("MagakageBoss").TransitionHP(boss.GetStatus()->maxHp));
                PlayParticle("ShadowBurst", boss.GetPosition());
            }
            else
            {
                StopAtHealth(boss, mDirection.battles.at("MagakageBoss").TransitionHP(boss.GetStatus()->maxHp), [this](Character& body)
                {
                    PlayParticle("ShadowBurst", body.GetPosition(), 2.f);
                    EmitSignal("OniTaiji.ShadowSplit");
                });
            }
            mBossEncounter.Track(boss);
            BindBossGauge(Phases().Current(), "禍影・桃太郎");
            if (auto* skin = boss.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>())
            {
                DressShadow(*skin);
            }
            toy::kit::FaceTowardPointXZ(boss, mPlayer->GetPosition());
        });
        OnEnemySpawned("MasterBoss", [this](Character& boss)
        {
            mBossEncounter.Track(boss);
            toy::kit::FaceTowardPointXZ(boss, mPlayer->GetPosition());
        });
        OnEnemySpawned("ShadowBeast", [this](Character& enemy)
        {
            PlayParticle("ShadowBurst", enemy.GetPosition());
            toy::kit::FaceTowardPointXZ(enemy, mPlayer->GetPosition());
        });
        return;
    }
    // 第二陣は二種類の敵が出るため、各陣の最初の一体でだけ鳴らす。
    const auto playGuardSpawn = [this](Character&)
    {
        const auto& phase = Phases().Current();
        if ((phase == "Wave1" || phase == "Wave2" || phase == "Wave3") && mIslandCut.BeginPhase(phase))
        {
            sound::kShadowSpawn.Play(GetApp());
        }
    };
    OnEnemySpawned("Orc", playGuardSpawn);
    OnEnemySpawned("Dino", playGuardSpawn);
    OnNPCSpawned("Master", [this](Prefab& npc) { mMaster = npc.GetTargetHandle(); });
    OnEnemySpawned("Rasetsumaru", [this](Character& boss)
    {
        if (const auto status = boss.GetStatus())
        {
            mBossEncounter.Track(boss);
            mHp = status->hp;
            mMaxHp = status->maxHp;
        }
    });
    ConnectSlot(Events::Status::HPChanged, [this](const Event& event)
    {
        if (mBossEncounter.Matches(event.source))
        {
            mHp = static_cast<int>(std::get<std::int64_t>(event.payload.at("currentHp")));
        }
    });
    ConnectSlot(Events::Character::Died, [this](const Event& event)
    {
        mWon |= mBossEncounter.Matches(event.source);
    });
}

} // namespace onitaiji
