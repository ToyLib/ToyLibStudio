#include "../Audio/CombatSound.h"
#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Utils/Log.h"
#include <algorithm>
#include <utility>

namespace onitaiji
{

void VillageScene::SetRiftVisible(bool visible)
{
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    for (const auto& group : GetSceneLayoutDesc()->spawners)
    {
        if (group.id == "VillageRift" && !group.points.empty())
        {
            seal->SetPosition(group.points.front().position + Vector3(0, .15f, 0));
            break;
        }
    }
    seal->GetComponent<toy::MeshComponent>()->SetVisible(visible);
    auto* light = seal->GetComponent<toy::PointLightComponent>();
    light->SetColor(Vector3(1.f, .12f, .04f));
    light->SetIntensity(6.f);
    light->SetEnabled(visible);
}

void VillageScene::UpdateSarukichiArrival(float dt)
{
    auto* monkey = dynamic_cast<toy::kit::Character*>(PlacedPrefab("RunningSarukichi").Resolve());
    if (!monkey)
    {
        toy::LogError("Village: missing RunningSarukichi");
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const Vector3 goal(1.8f, 0, -8.f);
    if (mThirdWave.mArrivalTime == 0.f)
    {
        RestoreDefenders();
        mProgress->ClearSecondWave();
        if (mSecondWave.mJoinHisui)
        {
            auto join = std::exchange(mSecondWave.mJoinHisui, {});
            join();
        }
        mPlayer->SetPosition(Vector3(-1.8f, 0, -9.f));
        toy::kit::FaceTowardPointXZ(*mPlayer, goal);
        monkey->SetCollisionEnabled(false);
        monkey->PlayAnimation(mThirdWave.mMonkeyRun);
        sound::kMonkeyCry.Play(GetApp());
        SetRiftVisible(true);
        mThirdWave.mView = camera->BeginTemporaryView(Vector3(4.5f, 5.f, -9.5f), monkey->GetPosition(), .5f);
    }
    const auto previous = mThirdWave.mArrivalTime;
    mThirdWave.mArrivalTime += dt;
    const float t = std::clamp((mThirdWave.mArrivalTime - .45f) / 2.25f, 0.f, 1.f);
    monkey->SetPosition(goal + Vector3(-1.8f, 0, 13.f) * (1.f - t));
    if (t < 1.f)
    {
        toy::kit::FaceTowardPointXZ(*monkey, goal);
    }
    else if (previous < 2.7f)
    {
        monkey->PlayAnimation(mThirdWave.mMonkeyIdle);
        toy::kit::FaceTowardPointXZ(*monkey, mPlayer->GetPosition());
        PlayParticle("PeachPurify", goal);
    }
    if (mThirdWave.mView)
    {
        camera->RetargetTemporaryView(mThirdWave.mView, Vector3(4.5f, 5.f, -9.5f), monkey->GetPosition() + Vector3(0, 1.6f, 0), .1f);
        camera->UpdateTemporaryView(mThirdWave.mView, dt);
    }
}

bool VillageScene::PurifyRift()
{
    const auto pos = PlacedActor("ShadowSeal").Resolve()->GetPosition();
    if (!mThirdWave.mThirdReady || Phases().Current() != "VillageWave3" || !toy::kit::NearXZ(mPlayer->GetPosition(), pos, 4.f))
    {
        return false;
    }
    SetRiftVisible(false);
    PlayParticle("PeachPurify", pos);
    EmitSignal("OniTaiji.RiftBurned");
    return true;
}

int VillageScene::RemainingBeasts() const
{
    return static_cast<int>(std::ranges::count_if(mThirdWave.mRiftBeasts, [](const auto& handle)
    {
        auto* beast = handle.Resolve();
        return beast && !beast->IsDefeated();
    }));
}

void VillageScene::JoinDefenders()
{
    // 再挑戦・直接開始時にも三人を揃える。
    for (auto* spawn : {&mSecondWave.mJoinHisui, &mThirdWave.mJoinSarukichi})
    {
        if (*spawn)
        {
            auto join = std::exchange(*spawn, {});
            join();
        }
    }
}

void VillageScene::UpdateThirdWave()
{
    const auto& phase = Phases().Current();
    if (!mThirdWave.mThirdReady)
    {
        JoinDefenders();
        mThirdWave.mThirdReady = true;
        mRetryPhase = "VillageWave3";
        for (const auto& member : PartyMembers())
        {
            if (auto* actor = member.Resolve())
            {
                LimitToApproach(*actor);
            }
        }
        SetRiftVisible(phase == "VillageWave3");
        mPlayer->SetPosition(Vector3(-1.5f, 0, -11));
        toy::kit::FaceTowardPointXZ(*mPlayer, PlacedActor("ShadowSeal").Resolve()->GetPosition());
        if (auto* camera = mPlayer->GetOrbitCamera())
        {
            camera->InheritView(Vector3(-1.5f, 17.f, -17.f), Vector3(-1.5f, 1.f, -8.f));
        }
    }
    // 浄化前の撃破数は数えず、生成済みの個体が残っているかを確認する。
    if (phase == "VillageWave3Purified" && !mThirdWave.mRiftBeasts.empty() && RemainingBeasts() == 0)
    {
        EmitSignal("OniTaiji.PackDefeated");
    }
}

} // namespace onitaiji
