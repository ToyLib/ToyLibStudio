#include "VillageScene.h"
#include "../Audio/EventSound.h"
#include "../Audio/CombatSound.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
void VillageScene::UpdateMorning(float dt)
{
    const auto& phase = Phases().Current();
    const bool walking = phase == "VillageReturnMorningWalk";
    if (walking && mWalkReady)
    {
        mReturnCut.Update(dt, *GetApp()->GetCameraManager(), mDeparture.mView);
        CheckRiverPath();
        return;
    }
    const bool alone = walking || phase == "VillageReturnMorningAlone";
    auto* camera = GetApp()->GetCameraManager();
    auto* dog = dynamic_cast<toy::kit::Character*>(PlacedPrefab(kDog).Resolve());
    auto* bird = dynamic_cast<toy::kit::Character*>(PlacedPrefab("FlyingHisui").Resolve());
    auto* monkey = dynamic_cast<toy::kit::Character*>(PlacedPrefab("RunningSarukichi").Resolve());
    const auto* group = FindMarker("MorningGroup");
    const auto* road = FindMarker("CoastRoad");
    if (!road || !group || !mPlayer || (!alone && (!dog || !bird || !monkey)))
    {
        RequestChange("Title");
        return;
    }
    const auto start = road->position;
    const auto hero = start - Vector3(0, 0, 4.5f);
    const auto birdStart = start + Vector3(-2, .75f, -.6f);
    const auto monkeyStart = start + Vector3(2, 0, -.6f);
    const auto focus = start + Vector3(0, 1.2f, -1.5f);
    if (!mMorningReady)
    {
        if (!ApplyScenarioEnvironment("Dawn"))
        {
            RequestChange("Title");
            return;
        }
        if (mDeparture.mView)
        {
            camera->CancelTemporaryView(mDeparture.mView);
            mDeparture.mView = 0;
        }
        if (auto* lamp = mPorchLamp.Resolve())
        {
            lamp->DestroyActor();
        }
        if (mPorchReady)
        {
            auto* house = PlacedActor("Farmhouse1").Resolve();
            house->SetPosition(mHousePosition);
            house->SetScale(mHouseScale);
        }
        // 食卓までの追従役を退場させ、別れの場面は台本用の三獣だけで進める。
        for (const auto* id : {"VillageGuard", "VillageHisui", "VillageSarukichi"})
        {
            if (auto* ally = PlacedPrefab(id).Resolve())
            {
                ally->Despawn();
            }
        }
        ApplyNameBoardDistance({.maxDistance = 1.f});
        for (auto* body : {mPlayer, dog, bird, monkey})
        {
            if (body)
            {
                body->SetCollisionEnabled(false);
                if (auto* gravity = body->Gravity())
                {
                    gravity->SetTickEnabled(false);
                }
            }
        }
        mPlayer->SetPosition(hero);
        toy::kit::FaceTowardPointXZ(*mPlayer, start);
        if (!alone)
        {
            dog->SetPosition(start);
            bird->SetPosition(birdStart);
            monkey->SetPosition(monkeyStart);
            for (auto* guest : {dog, bird, monkey})
            {
                toy::kit::FaceTowardPointXZ(*guest, hero);
            }
        }
        if (auto* orbit = mPlayer->GetOrbitCamera())
        {
            orbit->InheritView(group->position, focus);
        }
        mMorningReady = true;
    }
    HideStatus();
    if (walking)
    {
        mPlayer->SetCollisionEnabled(true);
        if (auto* gravity = mPlayer->Gravity())
        {
            gravity->SetTickEnabled(true);
        }
        auto* skin = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        if (auto* motion = skin ? skin->Animation() : nullptr)
        {
            motion->Resume();
        }
        if (const auto player = Players().find(mPlayer->DefinitionId()); player != Players().end())
        {
            mPlayer->PlayAnimation(player->second.data.ResolvePlayerMotions().idle);
        }
        toy::kit::FaceTowardPointXZ(*mPlayer, hero - Vector3(0, 0, 1));
        // 見送り前の集合位置には戻らず、散策開始時の視点に直接つなぐ。
        const auto& shot = mDirection.cuts.at("MorningWalk").shots.front();
        const auto eye = hero + Vector3(shot.eye[0], shot.eye[1], shot.eye[2]);
        const auto target = hero + Vector3(shot.target[0], shot.target[1], shot.target[2]);
        if (auto* orbit = mPlayer->GetOrbitCamera())
        {
            orbit->InheritView(eye, target);
        }
        BeginReturnCut();
        if (mDeparture.mView)
        {
            mReturnCut.Shot(eye, target, shot.blend).Wait(shot.blend).HoldView();
            mReturnCut.Update(0.f, *camera, mDeparture.mView);
        }
        mWalkReady = true;
        return;
    }
    HoldSheathedPose();
    if (phase == "VillageReturnMorning" && mFarewellStarted)
    {
        return;
    }
    const bool sendoff = phase == "VillageReturnMorningSendoff";
    if (BeginReturnCut())
    {
        if (sendoff)
        {
            BeginSendoff();
        }
        else if (alone)
        {
            const auto& cut = mDirection.cuts.at("MorningAlone");
            toy::kit::cutscene::AppendShots(mReturnCut, cut, [start](const auto& v)
            {
                return start + Vector3(v[0], v[1], v[2]);
            }, {});
        }
        else
        {
            mReturnCut.Shot(group->position, focus, 0.f);
        }
    }
    if (mReturnCut.Update(dt, *camera, mDeparture.mView) && (alone || sendoff))
    {
        EmitSignal(alone ? "OniTaiji.MorningWalk" : "OniTaiji.GuardiansDeparted");
    }
}

bool VillageScene::BeginReturnCut()
{
    if (mReturnPhase == Phases().Current())
    {
        return false;
    }
    mReturnPhase = Phases().Current();
    mReturnCut.Reset();
    return true;
}

void VillageScene::BeginSendoff()
{
    using toy::kit::cutscene::Cutscene;
    const auto start = FindMarker("CoastRoad")->position;
    const auto hero = mPlayer->GetPosition();
    auto* bird = dynamic_cast<toy::kit::Character*>(PlacedPrefab("FlyingHisui").Resolve());
    auto* monkey = dynamic_cast<toy::kit::Character*>(PlacedPrefab("RunningSarukichi").Resolve());
    auto* dog = dynamic_cast<toy::kit::Character*>(PlacedPrefab(kDog).Resolve());
    auto cut = mDirection.cuts.at("MorningSendoff");
    const auto take = [&](const char* key)
    {
        const float time = cut.cues.at(key);
        cut.cues.erase(key);
        return time;
    };
    const float fly = take("Fly");
    const float climb = take("Climb");
    const float run = take("Run");
    const float stop = take("Stop");
    const float leave = take("Leave");
    Cutscene shots, flight, leap, departure;
    toy::kit::cutscene::AppendShots(shots, cut, [start](const auto& v)
    {
        return start + Vector3(v[0], v[1], v[2]);
    }, {
        {"Wing", [this]() { sound::kWing.Play(GetApp()); }},
        {"LookDog", [this, start]() { toy::kit::FaceTowardPointXZ(*mPlayer, start); }},
        {"Bark", [this, dog]()
        {
            dog->PlayAnimationOnce(mRun.mBarkClip, mRun.mIdleClip);
            sound::kBark.Play(GetApp());
        }}
    });
    flight.Wait(fly).Do([this, bird]()
    {
        sound::kBirdCry.Play(GetApp());
        bird->PlayAnimation(mSecondWave.mGlideClip);
        toy::kit::FaceDirectionXZ(*bird, Vector3(-.65f, 0, 1));
    }).Tween(3.f, [this, bird, origin = bird->GetPosition()](float t)
    {
        bird->SetPosition(origin + Vector3(-12*t*t, 12*t, 17*t*t));
        toy::kit::FaceTowardPointXZ(*mPlayer, bird->GetPosition());
    }).Do([bird]() { bird->SetVisible(false); });

    leap.Wait(climb).Do([this, monkey]()
    {
        sound::kMonkeyCry.Play(GetApp());
        monkey->PlayAnimation(mThirdWave.mMonkeyRun);
    }).Tween(4.f, [this, monkey, origin = monkey->GetPosition(), look = cut.cues.at("LookDog")](float t)
    {
        const float jump = std::clamp((t - .25f) * 4.f, 0.f, 1.f);
        monkey->SetPosition(origin + Vector3(13*t*t, 4.f*jump*(1.f-jump), 10*t));
        toy::kit::FaceDirectionXZ(*monkey, Vector3(2.6f*t, 0, 1));
        if (mReturnCut.Elapsed() < look)
        {
            toy::kit::FaceTowardPointXZ(*mPlayer, monkey->GetPosition());
        }
    }).Do([monkey]() { monkey->SetVisible(false); });

    const auto runDog = [this, dog]()
    {
        toy::kit::FaceDirectionXZ(*dog, Vector3::UnitZ);
        dog->PlayAnimation(mRun.mRunClip);
    };
    const auto move = [dog, start](float seconds)
    {
        dog->SetPosition(start + Vector3(0, 0, seconds * 4.6f));
    };
    const float first = stop - run;
    const float last = cut.Duration() - leave;
    departure.Wait(run).Do(runDog).Tween(first, [move, first](float t) { move(first * t); })
        .Do([this, dog, hero]()
        {
            toy::kit::FaceTowardPointXZ(*dog, hero);
            dog->PlayAnimation(mRun.mIdleClip);
        }).Wait(leave - stop).Do(runDog).Tween(last, [move, first, last](float t) { move(first + last * t); });
    mReturnCut.Parallel({shots, flight, leap, departure});
}

void VillageScene::AppendReturnShots(const std::map<std::string, toy::kit::cutscene::Cutscene::Action>& actions)
{
    const auto id = mReturnPhase.substr(std::string_view("VillageReturn").size());
    toy::kit::cutscene::AppendShots(mReturnCut, mDirection.cuts.at(id), [](const auto& v)
    {
        return Vector3(v[0], v[1], v[2]);
    }, actions);
}

void VillageScene::UpdatePeachHome(float dt)
{
    auto* grandfather = PlacedPrefab("Grandfather").Resolve();
    auto* grandmother = PlacedPrefab("Grandmother").Resolve();
    auto* peach = PlacedActor("CarriedPeach").Resolve();
    auto* skin = mPlayer ? mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    auto* motion = skin ? skin->Animation() : nullptr;
    if (!grandfather || !grandmother || !peach || !motion)
    {
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const Vector3 stop(0, 0, 3);
    if (!mDeparture.mView)
    {
        if (!ApplyScenarioEnvironment("Dawn"))
        {
            RequestChange("Title");
            return;
        }
        HideStatus();
        ApplyNameBoardDistance({.maxDistance = 1.f});
        grandfather->SetPosition(stop + Vector3(-1.05f, 0, 1.85f));
        grandmother->SetPosition(stop + Vector3(1.05f, 0, 2.25f));
        peach->GetComponent<toy::MeshComponent>()->SetVisible(true);
        // 後続フェーズへ直接入ったときも、最初の補間を同じ画角から始める。
        if (Phases().Current() != "VillageReturnPeach")
        {
            const auto& first = mDirection.cuts.at("Peach").shots.front();
            mDeparture.mView = camera->BeginTemporaryView(Vector3(first.eye[0], first.eye[1], first.eye[2]),
                Vector3(first.target[0], first.target[1], first.target[2]), 0.f);
        }
    }
    if (auto* panel = Hud().Panel("PlayerStatus"))
    {
        panel->SetVisible(false);
    }
    if (Phases().Current() == "VillageReturnFinalEnd")
    {
        return;
    }
    if (Phases().Current() == "VillageReturnFinalSpring" || Phases().Current() == "VillageReturnFinalTale" ||
        Phases().Current() == "VillageReturnFinalAct")
    {
        if (!mDeparture.mView)
        {
            mDeparture.mView = camera->BeginTemporaryView(Vector3(-2, 21, 22), Vector3(-3, 1, 0), 0.f);
        }
        UpdateSpring(dt);
        return;
    }
    const bool finale = Phases().Current().starts_with("VillageReturnFinal");
    const bool newborn = finale || Phases().Current() == "VillageReturnNewborn";
    bool arrived{};
    if (!newborn)
    {
        if (BeginReturnCut())
        {
            AppendReturnShots();
        }
        arrived = mReturnCut.Update(dt, *camera, mDeparture.mView);
    }
    // F9 でも桃を差し出した姿勢から始める。
    const float time = newborn ? mDirection.cuts.at("Peach").Duration() : mReturnCut.Elapsed();
    constexpr float kWalkEnd{5.f};
    const float t = std::min(1.f, time / kWalkEnd);
    const auto hero = stop - Vector3(0, 0, 7.f * (1.f - t));
    mPlayer->SetPosition(hero);
    toy::kit::FaceTowardPointXZ(*mPlayer, stop + Vector3(0, 0, 1));
    toy::kit::FaceTowardPointXZ(*grandfather, hero);
    toy::kit::FaceTowardPointXZ(*grandmother, hero);
    const int clip = motion->Find(t < 1.f ? "Armature_RPG|carry" : "Armature_RPG|cradle");
    if (clip < 0)
    {
        RequestChange("Title");
        return;
    }
    if (motion->CurrentClip() != clip)
    {
        motion->Play(clip);
    }
    motion->Pause();
    motion->Seek(t < 1.f ? std::fmod(time, 2.5f) : 2.49f);
    // 歩幅に合わせて桃を上下させ、足を止めたら二人にそっと差し出す。
    const float show = std::clamp((time - kWalkEnd) / 1.35f, 0.f, 1.f);
    const float bob = t < 1.f ? .04f * std::sin(16.f * Math::Pi * t) : 0.f;
    peach->SetPosition(hero + Vector3(0, 1.19f + bob, .64f) +
                       Vector3(0, .09f, .12f) * (show * show * (3.f - 2.f * show)));
    if (finale)
    {
        UpdateFinale(dt);
    }
    else if (newborn)
    {
        UpdateNewborn(dt);
    }
    else if (arrived)
    {
        EmitSignal("OniTaiji.ShowPeach");
    }
}

void VillageScene::UpdateNewborn(float dt)
{
    auto* peach = PlacedActor("CarriedPeach").Resolve();
    auto* baby = PlacedActor("SwaddledBaby").Resolve();
    auto* left = PlacedActor("PeachLeft").Resolve();
    auto* right = PlacedActor("PeachRight").Resolve();
    if (!baby || !left || !right || !peach)
    {
        RequestChange("Title");
        return;
    }
    const auto center = peach->GetPosition() + Vector3(0, .39f, 0);
    if (BeginReturnCut())
    {
        AppendReturnShots({
            {"MemoryIn", [this]()
            {
                toy::PostEffectDesc memory{};
                memory.stage0 = {.type = toy::PostEffectType::Sepia, .intensity = .72f};
                GetPostEffect().SetPostEffectOverride(memory);
                sound::kMemoryEnter.Play(GetApp());
            }},
            {"MemoryOut", [this]()
            {
                GetPostEffect().SetPostEffectOverride(std::nullopt);
                sound::kMemoryExit.Play(GetApp());
            }},
            {"Open", [this, center, peach, baby]()
            {
                sound::kLife.Play(GetApp());
                PlayParticle("PeachLife", center, .85f);
                peach->GetComponent<toy::MeshComponent>()->SetVisible(false);
                baby->GetComponent<toy::MeshComponent>()->SetVisible(true);
            }}
        });
    }
    if (mReturnCut.Update(dt, *GetApp()->GetCameraManager(), mDeparture.mView))
    {
        EmitSignal("OniTaiji.NoticeHorns");
    }
    const float elapsed = mReturnCut.Elapsed() - mDirection.cuts.at("Newborn").cues.at("Open");
    if (elapsed < 0.f)
    {
        return;
    }
    const auto ease = [](float t)
    {
        t = std::clamp(t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    const float open = ease(elapsed / 1.45f);
    const float fade = ease((elapsed - .8f) / 1.f);
    for (auto* half : {left, right})
    {
        const float side = half == left ? -1.f : 1.f;
        half->GetComponent<toy::MeshComponent>()->SetVisible(fade < 1.f);
        if (fade < 1.f)
        {
            const Quaternion roll(Vector3::UnitZ, -side * open * 1.15f);
            const float scale = peach->GetScale() * (1.f - .99f * fade);
            half->SetRotation(roll);
            half->SetScale(scale);
            half->SetPosition(center + Vector3(side * .32f, -.25f, .15f) * open -
                              Vector3::Transform(Vector3(0, .57f * scale, 0), roll));
        }
    }
    // 赤ん坊は腕の中で一度ふわりと浮き、呼吸に合わせてかすかに動く。
    baby->SetScale(.8f + .3f * open);
    baby->SetPosition(center + Vector3(0, .12f * std::sin(open * Math::Pi) + .009f * std::sin(elapsed * 3.f), .025f));
    baby->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitY, Math::Pi),
                                              Quaternion(Vector3::UnitZ, -.53f * open)));
}
} // namespace onitaiji
