#include "KitScenario/Cutscene/ShotSequence.h"
#include "../Field/PeachCommands.h"
#include "../Audio/EventSound.h"
#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "KitGameplay/MovementUtil.h"
#include <cmath>
#include <algorithm>
#include <utility>

namespace onitaiji
{

bool VillageScene::UseSealPower(toy::Button button)
{
    const auto& phase = Phases().Current();
    if (phase.starts_with("VillageWave2"))
    {
        return RevealPack();
    }
    if (phase == "VillageWave3")
    {
        return PurifyRift();
    }
    if (phase == "SealPurified")
    {
        mPeachHint = "この印はもう浄化されている";
        return false;
    }
    if (!FieldScene::UseSealPower(button))
    {
        return false;
    }
    if (button == kMemoryCommand.button)
    {
        mPeachHint = "雪原の桃が、祠の前に黒い印を映し出した";
    }
    return true;
}

void VillageScene::OnSealPurified()
{
    PlayParticle("PeachPurify", PlacedActor("ShadowSeal").Resolve()->GetPosition());
    if (auto* mist = mMist.mActor.Resolve())
    {
        if (auto* effect = mist->GetComponent<toy::ParticleComponent>())
        {
            effect->Stop();
        }
    }
    SetLanterns(0);
    EmitSignal("OniTaiji.SealPurified");
    mPeachHint = mDefense.mShadowFallen ? "山岳の桃が印を浄化した！" : "犬丸「桃太郎、見て！　獣の影が薄くなってる！」";
}

bool VillageScene::NearTablet() const
{
    return mPlayer && !mPlayer->IsDefeated() && mTablet.mActor.Resolve() &&
           toy::kit::NearXZ(mPlayer->GetPosition(), mTablet.mDropPosition, 2.8f);
}

void VillageScene::CreateTablet()
{
    auto* tag = CreateActor<toy::Actor>();
    mTablet.mActor = tag->GetHandle();
    mTablet.mBobTime = 0.f;
    const Vector3 wood(.055f, .028f, .023f);
    const Vector3 gold(1.f, .68f, .21f);
    auto box = [tag](Vector3 size, Vector3 offset, Vector3 color)
    {
        auto* part = tag->CreateComponent<toy::PrimitiveComponent>();
        part->SetBox(size);
        part->SetLocalPositon(offset);
        part->SetColor(color);
        part->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
    };
    if (Phases().Current() == "GrandmotherHealed")
    {
        // 三つの桃の共鳴で生じたひびに、雪原の桃の光が走る。
        const Vector3 ice(.35f, .83f, 1.f);
        box(Vector3(.025f, .18f, .134f), Vector3(-.09f, -.19f, 0), ice);
        box(Vector3(.14f, .025f, .134f), Vector3(-.03f, -.28f, 0), ice);
        box(Vector3(.025f, .29f, .134f), Vector3(.04f, -.42f, 0), ice);
    }
    // 割れた下端と、煤の中にのぞく金の紋。
    box(Vector3{.66f, .96f, .12f}, Vector3{}, wood);
    box(Vector3{.22f, .19f, .12f}, Vector3{-.22f, -.57f, 0}, wood);
    box(Vector3{.16f, .11f, .12f}, Vector3{.05f, -.53f, 0}, wood);
    box(Vector3{.54f, .035f, .13f}, Vector3{0, .36f, 0}, gold);
    for (const float x : {-.14f, 0.f, .14f})
    {
        auto* bead = tag->CreateComponent<toy::PrimitiveComponent>();
        bead->SetSphere(.085f);
        bead->SetLocalPositon(Vector3(x, x == 0.f ? .17f : .025f, 0));
        bead->SetColor(gold);
        bead->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
    }
    auto* glow = tag->CreateComponent<toy::PointLightComponent>();
    glow->SetColor(Phases().Current() == "GrandmotherHealed" ? Vector3(.35f, .83f, 1.f) : gold);
    glow->SetIntensity(3.f);
    glow->SetRadius(3.f);
}

void VillageScene::InspectTablet()
{
    // 手に取った札を正面から映す。桃太郎がカメラと札の間に入らないようにする。
    const auto focus = mPlayer->GetPosition() + Vector3(0, 1.8f, 1.f);
    auto* tag = mTablet.mActor.Resolve();
    if (Phases().Current() == "GrandmotherHealed")
    {
        sound::kMemory.Play(GetApp());
        mPlayer->SetVisible(false);
    }
    else
    {
        sound::kBlackMark.Play(GetApp());
    }
    tag->SetPosition(focus);
    tag->SetRotation(Quaternion(Vector3::UnitZ, -.14f));
    PlayParticle("PeachMemory", focus);
    mTablet.mBobTime = 0.f;
    const auto& shot = mDirection.cuts.at("Tablet").shots.at(0);
    mTablet.mCut.Reset();
    toy::kit::cutscene::StageShot(mTablet.mCut, shot, focus);
    mTablet.mCut.Wait(shot.duration);
    mTablet.mCut.Update(0.f, *GetApp()->GetCameraManager(), mTablet.mView);
    if (!mTablet.mView)
    {
        tag->DestroyActor();
        EmitSignal(Phases().Current() == "GrandmotherHealed" ? "OniTaiji.TabletResonated" : "OniTaiji.TabletFound");
    }
}

void VillageScene::UpdateTablet(float dt)
{
    if (mTablet.mView)
    {
        auto* camera = GetApp()->GetCameraManager();
        if (mTablet.mCut.Update(dt, *camera, mTablet.mView))
        {
            if (Phases().Current() == "GrandmotherHealed")
            {
                // 暗転が終わるまで木札の寄りを保つ。
                EmitSignal("OniTaiji.TabletResonated");
                return;
            }
            toy::kit::cutscene::CancelView(*camera, mTablet.mView);
            if (auto* tag = mTablet.mActor.Resolve())
            {
                tag->DestroyActor();
            }
            EmitSignal("OniTaiji.TabletFound");
        }
        return;
    }
    auto* tag = mTablet.mActor.Resolve();
    if (!tag)
    {
        mTablet.mDropPosition.y = 0.f;
        if (!SnapToTop(mTablet.mDropPosition))
        {
            mTablet.mDropPosition = mPlayer->GetPosition();
        }
        CreateTablet();
        tag = mTablet.mActor.Resolve();
        PlayParticle("ShadowBurst", mTablet.mDropPosition);
    }
    mTablet.mBobTime += dt;
    tag->SetPosition(mTablet.mDropPosition + Vector3(0, .95f + .12f * std::sin(3.f * mTablet.mBobTime), 0));
    tag->SetRotation(Quaternion(Vector3::UnitY, 1.6f * mTablet.mBobTime));
}

void VillageScene::LimitToApproach(toy::kit::Prefab& actor)
{
    // 追いかけ合う犬丸と獣が民家や祠の裏に回り込まない範囲。
    actor.SetPositionBoundsXZ(Vector3(-5.f, 0, -14.f), Vector3(5.f, 0, 2.f));
}

void VillageScene::RestoreDefenders()
{
    // 戦闘不能者は PartyMembers に含まれない。加入済みの配置だけを再生成する。
    mDefense.mDefenders.RestoreDefeated([this](const std::string& id)
    {
        auto* member = PlacedPrefab(id).Resolve();
        return member && member->IsDefeated();
    }, [this](const std::string& id)
    {
        if (auto* restored = PlacedPrefab(id).Resolve())
        {
            LimitToApproach(*restored);
            PlayParticle("PeachLife", restored->GetPosition());
        }
    });
}

void VillageScene::PrepareFirstWave()
{
    auto* dog = PlacedPrefab("VillageGuard").Resolve();
    if (!dog || !mPlayer)
    {
        toy::LogError("Village: missing first wave party");
        RequestChange("Title");
        return;
    }
    mDefense.mWaveReady = true;
    LimitToApproach(*mPlayer);
    LimitToApproach(*dog);
    mRetryPhase = "VillageWave1";
    // 参道の中央を空け、祠を背にして犬丸と並ぶ。
    const Vector3 target(0, 0, -4.f);
    mPlayer->SetPosition(Vector3(-1.5f, 0, -11.f));
    dog->SetPosition(Vector3(1.5f, 0, -11.f));
    toy::kit::FaceTowardPointXZ(*mPlayer, target);
    toy::kit::FaceTowardPointXZ(*dog, target);
    if (auto* camera = mPlayer->GetOrbitCamera())
    {
        camera->InheritView(Vector3(-1.5f, 15.f, -19.f), Vector3(-1.5f, 1.f, -9.f));
    }
    PlayParticle("ShadowWave", target);
}

void VillageScene::JoinBattle()
{
    if (!mDefense.mDefenders.Pending("VillageGuard"))
    {
        toy::LogError("Village: missing Inumaru companion placement");
        RequestChange("Title");
        return;
    }
    mRetryPhase = "PromiseKept";
    mDefense.mDefenders.Deploy("VillageGuard", mDefense.mGuardPosition);
}

void VillageScene::SetLanterns(int darkRows)
{
    if (darkRows == mDefense.mDarkRows)
    {
        return;
    }
    mDefense.mDarkRows = darkRows;
    // 左右三基ずつ。火袋を覆う薄い箱と点光源を同時に切り替える。
    for (int i = 0; i < 6; ++i)
    {
        auto* lantern = PlacedActor("StoneLantern" + std::to_string(i + 1)).Resolve();
        if (!lantern)
        {
            toy::LogError("Village: missing stone lantern %d", i + 1);
            RequestChange("Title");
            return;
        }
        auto* lamp = lantern->GetComponent<toy::PrimitiveComponent>();
        auto* light = lantern->GetComponent<toy::PointLightComponent>();
        if (!lamp)
        {
            lamp = lantern->CreateComponent<toy::PrimitiveComponent>();
            lamp->SetBox(Vector3(.72f, .57f, .72f));
            lamp->SetLocalPositon(Vector3(0, 2, 0));
            lamp->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
        }
        if (!light)
        {
            light = lantern->CreateComponent<toy::PointLightComponent>();
            light->SetLocalOffset(Vector3(0, 2, 0));
            light->SetColor(Vector3(1.f, .48f, .12f));
            light->SetRadius(5.f);
            light->SetIntensity(2.2f);
        }
        const bool lit = i % 3 >= darkRows;
        lamp->SetColor(lit ? Vector3(1.f, .65f, .23f) : Vector3(.035f, .028f, .05f));
        light->SetEnabled(lit);
    }
}

bool VillageScene::StartMist()
{
    const auto* source = FindMarker("MistSource");
    auto* mist = source ? PlayParticle("ShadowMist", source->position) : nullptr;
    if (!mist)
    {
        toy::LogError("Village: missing shadow battle setup");
        RequestChange("Title");
        return false;
    }
    mMist.mActor = mist->GetHandle();
    if (auto* shrine = PlacedActor("PeachShrine").Resolve())
    {
        if (auto* light = shrine->GetComponent<toy::PointLightComponent>())
        {
            light->SetEnabled(false);
        }
    }
    return true;
}

void VillageScene::UpdateMist(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    if (!mMist.mCut.Started())
    {
        const auto& cut = mDirection.cuts.at("Mist");
        const auto& shot = cut.shots.at(0);
        const auto* eye = FindMarker("MistEye");
        const auto* source = FindMarker("MistSource");
        if (!eye || !source)
        {
            RequestChange("Title");
            return;
        }
        const float wave = cut.cues.at("Wave");
        const float reach = cut.cues.at("Reach");
        mMist.mCut.Wait(cut.LeadIn()).Do([this]()
        {
            const auto* dog = PlacedPrefab(kDog).Resolve();
            if (!dog || !mDefense.mDefenders.Pending("VillageGuard") || !StartMist())
            {
                RequestChange("Title");
                return;
            }
            sound::kDarkMist.Play(GetApp());
            mDefense.mGuardPosition = dog->GetPosition();
        }).Shot(eye->position, source->position, shot.blend).Wait(wave - cut.LeadIn()).Do([this, pos = source->position]()
        {
            if (!PlayParticle("ShadowWave", pos))
            {
                RequestChange("Title");
            }
        });
        // 低フレームレートでも霧が通過した列を順番に消灯する。
        const auto extinguish = [this](int rows)
        {
            sound::kLanternOut.Play(GetApp());
            SetLanterns(rows);
        };
        const float travel = reach - wave;
        toy::kit::cutscene::Cutscene lights;
        lights.Do([extinguish]() { extinguish(1); }).Wait(.4f * travel)
            .Do([extinguish]() { extinguish(2); }).Wait(.56f * travel)
            .Do([extinguish]() { extinguish(3); });
        toy::kit::cutscene::Cutscene pan;
        pan.Follow(travel, [shot](float t)
        {
            const auto eye = Vector3::Lerp(Vector3(0, 6.5f, -5), toy::kit::cutscene::ShotOffset(shot.eye), t);
            const auto target = Vector3::Lerp(Vector3(0, 1, -17), toy::kit::cutscene::ShotOffset(shot.target), t);
            return std::pair{eye, target};
        });
        mMist.mCut.Parallel({pan, lights}).Wait(cut.Duration() - reach);
    }
    if (mMist.mCut.Update(dt, *camera, mMist.mView))
    {
        toy::kit::cutscene::CancelView(*camera, mMist.mView);
        EmitSignal("OniTaiji.LanternsOut");
    }
}

} // namespace onitaiji
