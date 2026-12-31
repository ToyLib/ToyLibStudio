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
constexpr float kLookUpstream{1.2f};
constexpr float kDriftSeconds{7.f};
constexpr float kRevealEnd{kLookUpstream + kDriftSeconds + 1.7f};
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
            if (mCradle.Elapsed() < .65f)
            {
                return {};
            }
            if (mCradle.Elapsed() < 3.f)
            {
                return "桃の中から、赤ん坊の泣き声がします。　おぎゃあ……おぎゃあ……";
            }
            if (mCradle.Elapsed() < 5.6f)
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
            if (mAfterMemoryTime >= 4.f)
            {
                return "川に背を向け、来た道を戻って村の二人に話を聞こう";
            }
            return "桃太郎「ぼくを川に流したのは……師匠だったの？」";
        }
        if (Phases().Current() != "Riverbank")
        {
            return {};
        }
        if (mPeachTime < kLookUpstream)
        {
            return "清流　犬丸はじっと川上を見つめている";
        }
        if (mPeachTime < kLookUpstream + kDriftSeconds * .75f)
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
    const auto* eye = FindMarker("PastRiver");
    if (!FindMarker("VillagePath") || !mesh || !shore || !memory || !memory->GetComponent<toy::MeshComponent>() || !end || !eye)
    {
        toy::LogError("River: missing peach model or river marker");
        RequestChange("Title");
        return;
    }
    mUpstream = peach->GetPosition();
    mShallows = shore->position;
    const auto& phase = Phases().Current();
    if (phase.starts_with("RiverMorning"))
    {
        mDirection = toy::kit::DirectionDocument(Paths(), GetSceneID()).Baseline();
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
            UpdateMorningPeach(0.f);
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
    mRiverEye = eye->position;
    memory->GetComponent<toy::MeshComponent>()->SetVisible(false);
    mesh->SetVisible(Phases().Current() != "Approach");
    if (Phases().Current() != "Approach" && Phases().Current() != "Riverbank")
    {
        mPeachTime = kRevealEnd;
        peach->SetPosition(mShallows);
        if (Phases().Current() == "Awaken")
        {
            mReleaseTime = 5.f;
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
    if (phase == "AfterMemory" && mMemoryView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mMemoryView);
        mMemoryView = 0;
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
        UpdateMorningPeach(dt);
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
            mAfterMemoryTime += dt;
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

void RiverScene::UpdateMorningPeach(float dt)
{
    auto* fruit = PlacedActor("MemoryPeach").Resolve();
    if (Phases().Current() == "RiverMorningPeach")
    {
        // 拾うまでの散策中は水面の揺れだけを継続する。
        mPeachTime += dt;
        PlacePeach(*fruit, mPeachTime, 1.f, true);
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mDrift.Started())
    {
        fruit->GetComponent<toy::MeshComponent>()->SetVisible(true);
        const auto& shots = mDirection.cuts.at("MorningDrift").shots;
        const auto offset = [](const auto& v) { return Vector3(v[0], v[1], v[2]); };
        const auto& look = shots.at(0);
        const auto& follow = shots.at(1);
        const auto& close = shots.at(2);
        const auto track = [this, camera, fruit, from = offset(follow.eye), to = offset(close.eye),
                            focus = offset(follow.target), end = offset(close.target)](float t)
        {
            const auto pos = PlacePeach(*fruit, mDrift.Elapsed(), t, true);
            const float turn = t * t * (3.f - 2.f * t);
            auto eye = Vector3::Lerp(from, to, turn);
            eye.z = from.z + (to.z - from.z) * std::clamp((t - .7f) / .3f, 0.f, 1.f);
            camera->RetargetTemporaryView(mPeachView, pos + eye, pos + Vector3::Lerp(focus, end, turn), 0.f);
        };
        mDrift.Shot(mUpstream + offset(look.eye), mUpstream + offset(look.target), look.blend)
            .Tween(look.duration, [this, fruit](float) { PlacePeach(*fruit, mDrift.Elapsed(), 0.f, true); })
            .Tween(follow.duration, track)
            .Tween(close.duration, [track](float) { track(1.f); })
            .ReturnView(.75f);
    }
    const bool arrived = mDrift.Update(dt, *camera, mPeachView);
    if (mDrift.Elapsed() >= mDirection.cuts.at("MorningDrift").Duration())
    {
        PlacePeach(*fruit, mDrift.Elapsed(), 1.f, true);
    }
    if (arrived)
    {
        mPeachTime = mDrift.Elapsed();
        EmitSignal("OniTaiji.PeachArrived");
    }
}

void RiverScene::UpdatePeach(float dt)
{
    const auto& phase = Phases().Current();
    auto* peach = PlacedActor(kPeach).Resolve();
    if (!peach)
    {
        RequestChange("Title");
        return;
    }
    const bool drifting = phase == "Riverbank";
    auto* camera = GetApp()->GetCameraManager();
    if (drifting && mPeachTime == 0.f)
    {
        peach->GetComponent<toy::MeshComponent>()->SetVisible(true);
        mPeachView = camera->BeginTemporaryView(mUpstream + Vector3(6, 3, 3), mUpstream, .9f);
    }

    const float reveal = kLookUpstream + .7f * kDriftSeconds;
    if (drifting && mPeachTime < reveal && mPeachTime + dt >= reveal)
    {
        sound::kBlackMark.Play(GetApp());
    }
    mPeachTime += dt;
    // 岸で流れが緩むにつれて、裏側の印がこちらを向く。
    const float t = std::clamp((mPeachTime - kLookUpstream) / kDriftSeconds, 0.f, 1.f);
    const auto pos = PlacePeach(*peach, mPeachTime, t, false);
    const float turn = t * t * (3.f - 2.f * t);
    if (!drifting)
    {
        return;
    }
    if (!mReturning && mPeachTime >= kRevealEnd)
    {
        camera->ReturnTemporaryView(mPeachView, .75f);
        mReturning = true;
    }
    else if (!mReturning && mPeachTime >= kLookUpstream)
    {
        // 犬丸の手前を通る間は水面側にカメラを置く。
        const float close = std::clamp((t - .7f) / .3f, 0.f, 1.f);
        const auto eye = pos + Vector3(6.f - 4.65f * turn, 3.05f, 3.f + 1.5f * close);
        camera->RetargetTemporaryView(mPeachView, eye, pos + Vector3(0, .58f * turn, 0), 0.f);
    }
    const auto state = camera->UpdateTemporaryView(mPeachView, dt);
    if (mReturning && (state == toy::CameraManager::ViewState::Restored ||
                       state == toy::CameraManager::ViewState::Inactive))
    {
        mPeachView = 0;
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
        toy::kit::cutscene::AppendShots(mCradle, mDirection.cuts.at("MorningCradle"), [this](const auto& v)
        {
            return mShallows + Vector3(v[0], v[1], v[2]);
        }, {{"Life", [this]()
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
    if (!mMemoryView)
    {
        // 会話カメラが解放されたフレームに川を映し、追従視点を挟まない。
        ShowMemory(true);
        toy::kit::FaceTowardPointXZ(*master, mReleaseStart);
        master->PlayAnimationOnce(mBowClip);
        mMemoryView = camera->BeginTemporaryView(mRiverEye, master->GetPosition() + Vector3(0, 1, 0), 0.f);
        if (!mMemoryView)
        {
            RequestChange("Title");
            return;
        }
    }
    // 一礼のあと、印のない桃が流れに乗る。現在の桃と同じ岸から下流を追う。
    mReleaseTime += dt;
    const float t = std::clamp((mReleaseTime - 1.f) / 4.f, 0.f, 1.f);
    auto pos = mReleaseStart + (mDownstream - mReleaseStart) * (t * t * (2.f - t));
    pos.y += .08f * std::sin(mReleaseTime * 3.6f);
    fruit->SetPosition(pos);
    const auto focus = pos + Vector3(0, 1.8f, 1.5f * (1.f - t));
    camera->RetargetTemporaryView(mMemoryView, mRiverEye + Vector3(10.f * t, 0, -6.f * t), focus, 0.f);
    if (t >= 1.f && Phases().Current() == "Release")
    {
        EmitSignal("OniTaiji.PeachReleased");
    }
}

void RiverScene::UnloadScene()
{
    mDrift.Reset();
    mCradle.Reset();
    if (mMemoryView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mMemoryView);
    }
    if (mPeachView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mPeachView);
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
