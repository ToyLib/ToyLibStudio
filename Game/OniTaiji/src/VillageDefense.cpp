#include "PeachCommands.h"
#include "EventSound.h"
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

FieldScene::PeachSlots VillageScene::PhasePeaches() const
{
    const auto& phase = Phases().Current();
    if (phase == "GrandmotherFound" || phase == "VillageWave1" ||
        phase == "VillageWave3Purified" || phase == "VillageWaveBoss")
    {
        return {true, false, false};
    }
    if (phase == "GrandmotherHealed")
    {
        return {false, true, false};
    }
    if (phase.starts_with("VillageWave2"))
    {
        return {true, true, false};
    }
    if (phase == "VillageWave3")
    {
        return {true, false, true};
    }
    if (phase == "PeachPowers" || phase == "SealPurified")
    {
        return {true, true, true};
    }
    return {};
}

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

bool VillageScene::CanTravel() const
{
    const auto& phase = Phases().Current();
    return phase == "RevisitLands" || phase == "SilentVillage" ||
        phase == "GrandmotherFound" || phase == "GrandmotherHealed";
}

bool VillageScene::IsBattlePhase() const
{
    const auto& phase = Phases().Current();
    return phase == "ShadowBattle" || phase.starts_with("VillageWave");
}

void VillageScene::OnSealPurified()
{
    if (auto* mist = mMist.Resolve())
    {
        if (auto* effect = mist->GetComponent<toy::ParticleComponent>())
        {
            effect->Stop();
        }
    }
    SetLanterns(0);
    EmitSignal("OniTaiji.SealPurified");
    mPeachHint = mShadowFallen ? "山岳の桃が印を浄化した！" : "犬丸「桃太郎、見て！　獣の影が薄くなってる！」";
}

bool VillageScene::NearTablet() const
{
    return mPlayer && !mPlayer->IsDefeated() && mTablet.Resolve() &&
           toy::kit::NearXZ(mPlayer->GetPosition(), mDropPosition, 2.8f);
}

void VillageScene::CreateTablet()
{
    auto* tag = CreateActor<toy::Actor>();
    mTablet = tag->GetHandle();
    mTabletTime = 0.f;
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
    auto* tag = mTablet.Resolve();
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
    mTabletTime = 0.f;
    mNightView = GetApp()->GetCameraManager()->BeginTemporaryView(focus + Vector3(0, .1f, 2.1f), focus, .25f);
    if (!mNightView)
    {
        tag->DestroyActor();
        EmitSignal(Phases().Current() == "GrandmotherHealed" ? "OniTaiji.TabletResonated" : "OniTaiji.TabletFound");
    }
}

void VillageScene::UpdateTablet(float dt)
{
    if (mNightView)
    {
        auto* camera = GetApp()->GetCameraManager();
        camera->UpdateTemporaryView(mNightView, dt);
        mTabletTime += dt;
        if (mTabletTime >= 1.6f)
        {
            if (Phases().Current() == "GrandmotherHealed")
            {
                // 暗転が終わるまで木札の寄りを保つ。
                EmitSignal("OniTaiji.TabletResonated");
                return;
            }
            camera->CancelTemporaryView(mNightView);
            mNightView = 0;
            if (auto* tag = mTablet.Resolve())
            {
                tag->DestroyActor();
            }
            EmitSignal("OniTaiji.TabletFound");
        }
        return;
    }
    auto* tag = mTablet.Resolve();
    if (!tag)
    {
        mDropPosition.y = 0.f;
        if (!SnapToTop(mDropPosition))
        {
            mDropPosition = mPlayer->GetPosition();
        }
        CreateTablet();
        tag = mTablet.Resolve();
        PlayParticle("ShadowBurst", mDropPosition);
    }
    mTabletTime += dt;
    tag->SetPosition(mDropPosition + Vector3(0, .95f + .12f * std::sin(3.f * mTabletTime), 0));
    tag->SetRotation(Quaternion(Vector3::UnitY, 1.6f * mTabletTime));
}

void VillageScene::LimitToApproach(toy::kit::Prefab& actor)
{
    // 追いかけ合う犬丸と獣が民家や祠の裏に回り込まない範囲。
    actor.SetPositionBoundsXZ(Vector3(-5.f, 0, -14.f), Vector3(5.f, 0, 2.f));
}

void VillageScene::RestoreDefenders()
{
    // 戦闘不能者は PartyMembers に含まれない。加入済みの配置だけを再生成する。
    for (const auto& [id, spawn] : mDefenderSpawns)
    {
        auto* member = PlacedPrefab(id).Resolve();
        if (member && member->IsDefeated())
        {
            spawn();
            if (auto* restored = PlacedPrefab(id).Resolve())
            {
                LimitToApproach(*restored);
                PlayParticle("PeachLife", restored->GetPosition());
            }
        }
    }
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
    mWaveReady = true;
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
    if (!mJoinBattle)
    {
        toy::LogError("Village: missing Inumaru companion placement");
        RequestChange("Title");
        return;
    }
    mRetryPhase = "PromiseKept";
    auto join = std::exchange(mJoinBattle, {});
    join();
}

void VillageScene::SetLanterns(int darkRows)
{
    if (darkRows == mDarkRows)
    {
        return;
    }
    mDarkRows = darkRows;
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
    mMist = mist->GetHandle();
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
    const float previous = mMistTime;
    mMistTime += dt;
    if (mMistTime < 3.f)
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mNightView)
    {
        const auto* eye = FindMarker("MistEye");
        const auto* source = FindMarker("MistSource");
        const auto* dog = PlacedPrefab(kDog).Resolve();
        if (!eye || !dog || !mJoinBattle || !source || !StartMist())
        {
            RequestChange("Title");
            return;
        }
        sound::kDarkMist.Play(GetApp());
        mGuardPosition = dog->GetPosition();
        mNightView = camera->BeginTemporaryView(eye->position, source->position, .65f);
        if (!mNightView)
        {
            RequestChange("Title");
            return;
        }
    }
    // 祠から村の入口へ引きながら、霧に追いつかれた列から消灯する。
    // 戦闘中も残る薄い霧とは別に、消灯の間だけ道を走る濃い霧を放つ。
    constexpr float kWaveStart{4.5f};
    if (previous < kWaveStart && mMistTime >= kWaveStart)
    {
        const auto* source = FindMarker("MistSource");
        if (!source || !PlayParticle("ShadowWave", source->position))
        {
            toy::LogError("Village: missing ShadowWave");
            RequestChange("Title");
            return;
        }
    }
    const float travel = std::clamp((mMistTime - kWaveStart) / 4.f, 0.f, 1.f);
    if (travel > 0.f)
    {
        const float z = -5.f + 29.f * travel;
        camera->RetargetTemporaryView(mNightView, Vector3(0, 6.5f + 3.f * travel, z),
                                      Vector3(0, 1, z - 12.f), 0.f);
    }
    const int rows = mMistTime < kWaveStart ? 0 : travel < .4f ? 1 : travel < .96f ? 2 : 3;
    if (rows > 0 && rows > mDarkRows)
    {
        sound::kLanternOut.Play(GetApp());
    }
    SetLanterns(rows);
    camera->UpdateTemporaryView(mNightView, dt);
    if (mMistTime >= 9.f)
    {
        camera->CancelTemporaryView(mNightView);
        mNightView = 0;
        EmitSignal("OniTaiji.LanternsOut");
    }
}

} // namespace onitaiji
