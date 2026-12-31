#include "../Audio/EventSound.h"
#include "RiverScene.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Camera/CameraManager.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

namespace
{
constexpr auto kPeach{"RiverPeach"};
}

void RiverScene::DefineWorld()
{
    if (!mDirectStart && mProgress->ReturnedFromIsland())
    {
        SetInitialPhase("RiverMorning");
    }
    RegisterCast("InumaruCompanion");
    RegisterCast("YoungMaster", [this](const toy::kit::MotionDesc& motions)
    {
        mBowClip = motions.custom.at("bow");
    });
    RegisterCast("Rasetsumaru");
    SetPhaseScenarioPlayer([this](const std::string& scenario) { PlayMemory(scenario); });
}

void RiverScene::BindObjectiveText()
{
    Hud().BindText("Objective", [this]() -> std::string
    {
        if (Phases().Current() == "RiverMorningCradle")
        {
            if (mCradle.Elapsed() < mDirection.cuts.at("MorningCradle").cues.at("Caption1"))
            {
                return {};
            }
            if (mCradle.Elapsed() < mDirection.cuts.at("MorningCradle").cues.at("Caption2"))
            {
                return "桃の中から、赤ん坊の泣き声がします。　おぎゃあ……おぎゃあ……";
            }
            if (mCradle.Elapsed() < mDirection.cuts.at("MorningCradle").cues.at("Caption3"))
            {
                return "桃太郎「……だいじょうぶ。ここにいるよ。」";
            }
            return {};
        }
        if (Phases().Current() == "RiverMorning")
        {
            return "朝の清流　川岸へ近づこう";
        }
        if (Phases().Current() == "RiverMorningDrift")
        {
            const auto& shots = mDirection.cuts.at("MorningDrift").shots;
            if (mDrift.Elapsed() < shots.at(0).duration)
            {
                return {};
            }
            return mDrift.Elapsed() < shots[0].duration + shots.at(1).duration * .75f ?
                "どんぶらこ、どんぶらこ。川上から、大きな桃が流れてきました。" :
                "桃太郎「……今度は、黒い印がない。」";
        }
        if (Phases().Current() == "Approach")
        {
            return "清流　川辺で待つ犬丸に近づこう";
        }
        if (Phases().Current() == "MarkedPeach")
        {
            return "清流　水際まで近づいて、桃の黒い印に触れよう";
        }
        if (Phases().Current() == "Release")
        {
            return "若い師匠は、そっと桃を川に流しました。";
        }
        if (Phases().Current() == "AfterMemory")
        {
            if (mAfterMemory.Started() && !mAfterMemory.Playing())
            {
                return "川に背を向け、来た道を戻って村の二人に話を聞こう";
            }
            return "桃太郎「ぼくを川に流したのは……師匠だったの？」";
        }
        if (Phases().Current() != "Riverbank")
        {
            return {};
        }
        const auto& shots = mDirection.cuts.at("BlackDrift").shots;
        if (mDrift.Elapsed() < shots.at(0).duration)
        {
            return "清流　犬丸はじっと川上を見つめている";
        }
        if (mDrift.Elapsed() < shots.at(0).duration + shots.at(1).duration * .75f)
        {
            return "ドンブラコ、ドンブラコと、大きな桃が流れてきました。";
        }
        return "桃太郎「……あの黒い印、犬丸の首輪にあったのと同じだ」";
    });
}

void RiverScene::OnCharactersPlaced()
{
    auto* peach = PlacedActor(kPeach).Resolve();
    const auto* shore = FindMarker("PeachShallows");
    auto* mesh = peach ? peach->GetComponent<toy::MeshComponent>() : nullptr;
    auto* memory = PlacedActor("MemoryPeach").Resolve();
    const auto* end = FindMarker("Downstream");
    if (!FindMarker("VillagePath") || !mesh || !shore || !memory || !memory->GetComponent<toy::MeshComponent>() || !end)
    {
        toy::LogError("River: missing peach model or river marker");
        RequestChange("Title");
        return;
    }
    mDirection = toy::kit::DirectionDocument(Paths(), GetSceneID()).Baseline();
    mUpstream = peach->GetPosition();
    mShallows = shore->position;
    const auto& phase = Phases().Current();
    if (phase.starts_with("RiverMorning"))
    {
        mesh->SetVisible(false);
        memory->GetComponent<toy::MeshComponent>()->SetVisible(false);
        if (mPlayer)
        {
            if (phase != "RiverMorning")
            {
                mPlayer->SetPosition(Vector3(0, 0, phase == "RiverMorningDrift" ? 1.f : -2.6f));
            }
            toy::kit::FaceTowardPointXZ(*mPlayer, shore->position);
            if (auto* orbit = mPlayer->GetOrbitCamera())
            {
                const auto hero = mPlayer->GetPosition();
                orbit->InheritView(hero + Vector3(0, 4, 7), hero + Vector3(0, 1, 0));
            }
        }
        if (phase == "RiverMorningPeach")
        {
            mPeachTime = mDirection.cuts.at("MorningDrift").Duration();
            memory->GetComponent<toy::MeshComponent>()->SetVisible(true);
            UpdatePeach(0.f);
        }
        if (phase == "RiverMorningCradle")
        {
            UpdateCradle(0.f);
        }
        HideStatus();
        return;
    }
    // 帰路の判定範囲から離し、回想直後の自動帰村を防ぐ。
    if (mPlayer && Phases().Current() != "Approach")
    {
        mPlayer->SetPosition(Vector3(1, 0, -2.5f));
    }
    mReleaseStart = memory->GetPosition();
    mDownstream = end->position;
    memory->GetComponent<toy::MeshComponent>()->SetVisible(false);
    mesh->SetVisible(Phases().Current() != "Approach");
    if (Phases().Current() != "Approach" && Phases().Current() != "Riverbank")
    {
        mPeachTime = mDirection.cuts.at("BlackDrift").Duration();
        peach->SetPosition(mShallows);
        if (Phases().Current() == "Awaken")
        {
            ReleasePeach(0.f);
        }
    }
}

void RiverScene::ProcessInput(const toy::InputState& input)
{
    const auto& phase = Phases().Current();
    if (phase.starts_with("RiverMorning"))
    {
        BlockCommandInput();
        if (phase == "RiverMorningDrift" || phase == "RiverMorningCradle")
        {
            ProcessPlayerInput({}, false);
            return;
        }
        ProcessPlayerInput(input, phase == "RiverMorningPeach" && input.Pressed(toy::Button::A));
        return;
    }
    if (phase != "Approach" && phase != "MarkedPeach" && phase != "AfterMemory")
    {
        ProcessPlayerInput({}, false);
        return;
    }
    FieldScene::ProcessInput(input);
}

void RiverScene::Update(float dt)
{
    FieldScene::Update(dt);
    // 水面の光だけを下流へ送る。モデル側の繰り返し幅は 12 メートル。
    if (auto* current = PlacedActor("RiverCurrent").Resolve())
    {
        mCurrentOffset = std::fmod(mCurrentOffset + dt * 1.8f, 12.f);
        current->SetPosition(Vector3(mCurrentOffset, 0, 0));
    }
    const auto& phase = Phases().Current();
    if (phase == "AfterMemory" && mRelease.Started())
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mMemoryView);
        mMemoryView = 0;
        mRelease.Reset();
        sound::kMemoryExit.Play(GetApp());
        ShowMemory(false);
    }
    if (phase == "RiverMorning")
    {
        if (mPlayer && toy::kit::NearXZ(mPlayer->GetPosition(), mShallows, 7.5f))
        {
            toy::kit::FaceTowardPointXZ(*mPlayer, mShallows);
            EmitSignal("OniTaiji.MorningBank");
        }
    }
    else if (phase == "RiverMorningCradle")
    {
        UpdateCradle(dt);
    }
    else if (phase == "RiverMorningDrift" || phase == "RiverMorningPeach")
    {
        UpdatePeach(dt);
    }
    else if (phase == "Release")
    {
        ReleasePeach(dt);
    }
    else if (phase == "Riverbank" || phase == "MarkedPeach" || phase == "AfterMemory")
    {
        UpdatePeach(dt);
        if (phase == "AfterMemory" && mPlayer)
        {
            if (!mAfterMemory.Started())
            {
                mAfterMemory.Wait(4.f);
            }
            mAfterMemory.Update(dt, *GetApp()->GetCameraManager(), mMemoryView);
            const auto* path = FindMarker("VillagePath");
            if (path && toy::kit::NearXZ(mPlayer->GetPosition(), path->position, 4.f))
            {
                mProgress->RecordRiverMemory();
                EmitSignal("OniTaiji.GoVillage");
            }
        }
    }
    else if (mPlayer && Phases().Current() == "Approach")
    {
        const auto* dog = PlacedPrefab("InumaruCompanion").Resolve();
        if (dog && toy::kit::NearXZ(mPlayer->GetPosition(), dog->GetPosition(), 3.5f))
        {
            EmitSignal("OniTaiji.FoundInumaru");
        }
    }
}

Vector3 RiverScene::PlacePeach(toy::Actor& peach, float time, float t, bool morning)
{
    const float travel = t * (1.5f - .5f * t * t);
    const float turn = t * t * (3.f - 2.f * t);
    auto pos = mUpstream + (mShallows - mUpstream) * travel;
    pos.y += .085f * std::sin(3.6f * time);
    pos.z += .38f * std::sin(Math::Pi * travel);
    const Quaternion yaw(Vector3::UnitY, -Math::Pi * (1.f - turn) + .08f * std::sin(time));
    const Quaternion roll(Vector3::UnitZ, .07f * std::sin(2.7f * time));
    const auto rotation = Quaternion::Concatenate(yaw, roll);
    // 印のない桃は底が原点なので、実の中心を印付きの桃と同じ水位に合わせる。
    const auto offset = morning ? Vector3::Transform(Vector3(0, .57f * peach.GetScale(), 0), rotation) : Vector3::Zero;
    peach.SetPosition(pos - offset);
    peach.SetRotation(rotation);

    return pos;
}

void RiverScene::UpdatePeach(float dt)
{
    const auto& phase = Phases().Current();
    const bool morning = phase.starts_with("RiverMorning");
    auto* fruit = PlacedActor(morning ? "MemoryPeach" : kPeach).Resolve();
    if (phase != "RiverMorningDrift" && phase != "Riverbank")
    {
        // 拾うまでの散策中は水面の揺れだけを継続する。
        mPeachTime += dt;
        PlacePeach(*fruit, mPeachTime, 1.f, morning);
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto& cut = mDirection.cuts.at(morning ? "MorningDrift" : "BlackDrift");
    if (!mDrift.Started())
    {
        fruit->GetComponent<toy::MeshComponent>()->SetVisible(true);
        const auto& shots = cut.shots;
        using toy::kit::cutscene::ShotOffset;
        const auto& look = shots.at(0);
        const auto& follow = shots.at(1);
        const auto& close = shots.at(2);
        const auto track = [this, camera, fruit, morning, from = ShotOffset(follow.eye), to = ShotOffset(close.eye),
                            focus = ShotOffset(follow.target), end = ShotOffset(close.target)](float t)
        {
            const auto pos = PlacePeach(*fruit, mDrift.Elapsed(), t, morning);
            const float turn = t * t * (3.f - 2.f * t);
            auto eye = Vector3::Lerp(from, to, turn);
            eye.z = from.z + (to.z - from.z) * std::clamp((t - .7f) / .3f, 0.f, 1.f);
            camera->RetargetTemporaryView(mPeachView, pos + eye, pos + Vector3::Lerp(focus, end, turn), 0.f);
        };
        mDrift.Shot(mUpstream + ShotOffset(look.eye), mUpstream + ShotOffset(look.target), look.blend)
            .Tween(look.duration, [this, fruit, morning](float)
            {
                PlacePeach(*fruit, mDrift.Elapsed(), 0.f, morning);
            });
        if (morning)
        {
            mDrift.Tween(follow.duration, track);
        }
        else
        {
            const float mark = cut.cues.at("Mark") - look.duration;
            const float turn = mark / follow.duration;
            mDrift.Tween(mark, [track, turn](float t) { track(t * turn); })
                .Do([this]() { sound::kBlackMark.Play(GetApp()); })
                .Tween(follow.duration - mark, [track, turn](float t) { track(turn + t * (1.f - turn)); });
        }
        mDrift.Tween(close.duration, [track](float) { track(1.f); }).ReturnView(.75f);
    }
    const bool arrived = mDrift.Update(dt, *camera, mPeachView);
    if (mDrift.Elapsed() >= cut.Duration())
    {
        PlacePeach(*fruit, mDrift.Elapsed(), 1.f, morning);
    }
    if (arrived)
    {
        mPeachTime = mDrift.Elapsed();
        EmitSignal("OniTaiji.PeachArrived");
    }
}

void RiverScene::UpdateCradle(float dt)
{
    auto* fruit = PlacedActor("MemoryPeach").Resolve();
    auto* skin = mPlayer ? mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    auto* motion = skin ? skin->Animation() : nullptr;
    const int clip = motion ? motion->Find("Armature_RPG|cradle") : -1;
    if (!fruit || clip < 0)
    {
        toy::LogError("River: missing peach or cradle animation");
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const Vector3 bank(0, 0, -2.6f);
    if (!mCradle.Started())
    {
        ApplyNameBoardDistance({.maxDistance = 1.f});
        HideStatus();
        Hud().ShowGaugeWhen("BossHP", [] { return false; });
        mFruitScale = fruit->GetScale();
        fruit->GetComponent<toy::MeshComponent>()->SetVisible(true);
        toy::kit::cutscene::AppendShots(mCradle, mDirection.cuts.at("MorningCradle"), mShallows, {{"Life", [this]()
        {
            sound::kLife.Play(GetApp());
            PlayParticle("PeachLife", mShallows, 1.25f);
        }}});
        // 桃の寄りの間に、岸の中央へ立ち位置をそろえる。
        mPlayer->SetPosition(bank);
        toy::kit::FaceTowardPointXZ(*mPlayer, mShallows);
    }
    if (auto* panel = Hud().Panel("PlayerStatus"))
    {
        panel->SetVisible(false);
    }
    if (mCradle.Update(dt, *camera, mPeachView))
    {
        mProgress->BringPeachHome();
        EmitSignal("OniTaiji.GoVillage");
        return;
    }
    const float time = mCradle.Elapsed();
    if (motion->CurrentClip() != clip)
    {
        motion->Play(clip);
    }
    motion->Pause();
    motion->Seek(std::clamp(time - 3.6f, 0.f, 2.49f));
    const auto ease = [](float value)
    {
        const float t = std::clamp(value, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    };
    const float reach = ease((time - 3.f) / 1.7f);
    const float lift = ease((time - 4.7f) / 1.4f);
    const float cry = std::max(0.f, 1.f - std::abs(time - 1.1f) * 2.f) +
                      std::max(0.f, 1.f - std::abs(time - 2.35f) * 2.f);
    const float scale = mFruitScale + (.68f - mFruitScale) * reach;
    auto center = Vector3::Lerp(mShallows, bank + Vector3(0, 1.42f, -.77f), reach);
    center += Vector3(0, .16f, .13f) * lift;
    center.y += .045f * std::sin(time * 3.6f);
    const Quaternion tilt(Vector3::UnitZ, .085f * cry * std::sin(18.f * time));
    fruit->SetScale(scale);
    fruit->SetRotation(tilt);
    fruit->SetPosition(center - Vector3::Transform(Vector3(0, .57f * scale, 0), tilt));
}

void RiverScene::ShowMemory(bool past)
{
    if (past)
    {
        toy::PostEffectDesc memory{};
        memory.stage0 = {.type = toy::PostEffectType::Sepia, .intensity = .8f};
        GetPostEffect().SetPostEffectOverride(memory);
    }
    else
    {
        GetPostEffect().SetPostEffectOverride(std::nullopt);
    }
    mPlayer->SetVisible(!past);
    PlacedPrefab(kPeach).Resolve()->SetVisible(!past);
    PlacedActor("MemoryPeach").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(past);
}

void RiverScene::PlayMemory(const std::string& scenario)
{
    const auto master = PlacedPrefab("YoungMaster");
    const auto oni = PlacedPrefab("Rasetsumaru");
    if (!mPlayer || !Dialogue() || !Dialogue()->Play(scenario, {"YoungMaster", master},
        {"Rasetsumaru", oni}, [this] { ReleasePeach(0.f); }, {.duration = 0.f}))
    {
        toy::LogError("River: cannot play %s", scenario.c_str());
        RequestChange("Title");
        return;
    }
    sound::kMemoryEnter.Play(GetApp());
    ShowMemory(true);
}

void RiverScene::ReleasePeach(float dt)
{
    auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("YoungMaster").Resolve());
    auto* fruit = PlacedActor("MemoryPeach").Resolve();
    auto* camera = GetApp()->GetCameraManager();
    if (!mPlayer || !master || !fruit)
    {
        RequestChange("Title");
        return;
    }
    using toy::kit::cutscene::ShotOffset;
    const auto& cut = mDirection.cuts.at("Release");
    if (!mRelease.Started())
    {
        // 会話カメラが解放されたフレームに川を映し、追従視点を挟まない。
        ShowMemory(true);
        toy::kit::FaceTowardPointXZ(*master, mReleaseStart);
        master->PlayAnimationOnce(mBowClip);
        const auto& bow = cut.shots.front();
        const auto& drift = cut.shots.back();
        const auto eye = ShotOffset(bow.eye);
        mRelease.Shot(eye, master->GetPosition() + ShotOffset(bow.target), bow.blend).Wait(bow.duration)
            .Shot(eye, mReleaseStart + ShotOffset(drift.target) + Vector3(0, 0, 1.5f), drift.blend)
            .Tween(drift.duration, [this, fruit, camera, eye, end = ShotOffset(drift.eye), target = ShotOffset(drift.target)](float t)
        {
            auto pos = mReleaseStart + (mDownstream - mReleaseStart) * (t * t * (2.f - t));
            pos.y += .08f * std::sin(mRelease.Elapsed() * 3.6f);
            fruit->SetPosition(pos);
            const auto focus = pos + target + Vector3(0, 0, 1.5f * (1.f - t));
            if (mMemoryView)
            {
                camera->FollowTemporaryView(mMemoryView, Vector3::Lerp(eye, end, t), focus);
            }
        });
    }
    const bool direct = Phases().Current() == "Awaken";
    const bool done = mRelease.Update(direct ? cut.Duration() : dt, *camera, mMemoryView);
    if (done && Phases().Current() == "Release")
    {
        EmitSignal("OniTaiji.PeachReleased");
    }
}

void RiverScene::UnloadScene()
{
    mAfterMemory.Reset();
    mRelease.Cancel(*GetApp()->GetCameraManager(), mMemoryView);
    mDrift.Cancel(*GetApp()->GetCameraManager(), mPeachView);
    mCradle.Reset();
    FieldScene::UnloadScene();
}

} // namespace onitaiji
