#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace onitaiji
{

void VillageScene::UpdateHisuiArrival(float dt)
{
    auto* bird = dynamic_cast<toy::kit::Character*>(PlacedPrefab("FlyingHisui").Resolve());
    if (!bird)
    {
        toy::LogError("Village: missing FlyingHisui");
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const Vector3 landing(2.f, 0, -9.f);
    if (mFlightTime == 0.f)
    {
        mProgress->ClearFirstWave();
        mPlayer->SetPosition(Vector3(-1.5f, 0, -10.f));
        toy::kit::FaceTowardPointXZ(*mPlayer, landing);
        bird->SetCollisionEnabled(false);
        if (auto* gravity = bird->Gravity())
        {
            gravity->SetTickEnabled(false);
        }
        bird->PlayAnimation(mGlideClip);
        mNightView = camera->BeginTemporaryView(Vector3(-4, 5, -14), bird->GetPosition(), .65f);
    }
    const float previous = mFlightTime;
    mFlightTime += dt;
    const float t = std::clamp((mFlightTime - .55f) / 2.6f, 0.f, 1.f);
    const auto position = landing + Vector3(-2.f, 10.f, 15.f) * (1.f - t) +
        Vector3(2.f, 1.f, 0) * std::sin(t * 3.141593f);
    bird->SetPosition(position);
    if (t < 1.f)
    {
        toy::kit::FaceTowardPointXZ(*bird, landing);
    }
    if (previous < 2.85f && mFlightTime >= 2.85f)
    {
        bird->PlayAnimationOnce(mLandClip, mBirdIdle);
        PlayParticle("PeachMemory", landing);
    }
    if (mNightView)
    {
        camera->RetargetTemporaryView(mNightView, Vector3(-4, 5, -14), position + Vector3(0, 1, 0), .1f);
        camera->UpdateTemporaryView(mNightView, dt);
    }
}

Vector3 VillageScene::PackCenter() const
{
    const auto id = Phases().Current().starts_with("VillageWave2West") ? "WestShadows" : "EastShadows";
    for (const auto& group : GetSceneLayoutDesc()->spawners)
    {
        if (group.id == id && !group.points.empty())
        {
            Vector3 sum{};
            for (const auto& point : group.points)
            {
                sum += point.position;
            }
            return sum * (1.f / group.points.size());
        }
    }
    throw std::runtime_error("Village: missing shadow pack");
}

bool VillageScene::RevealPack()
{
    if (!Phases().Current().ends_with("Mist"))
    {
        mPeachHint = "姿を現した獣を倒そう";
        return false;
    }
    const auto center = PackCenter();
    if (!toy::kit::NearXZ(mPlayer->GetPosition(), center, kPackRadius))
    {
        mPeachHint = "黒い霧にもっと近づこう";
        return false;
    }
    if (auto* mist = mPackMist.Resolve())
    {
        mist->DestroyActor();
        mPackMist = {};
    }
    PlayParticle("PeachMemory", center);
    mPeachHint = "雪原の桃が影の獣を映し出した！";
    EmitSignal("OniTaiji.PackRevealed");
    return true;
}

void VillageScene::UpdateSecondWave()
{
    const auto& phase = Phases().Current();
    if (!mSecondReady)
    {
        if (!mJoinHisui)
        {
            toy::LogError("Village: missing Hisui placement");
            RequestChange("Title");
            return;
        }
        auto join = std::exchange(mJoinHisui, {});
        join();
        mSecondReady = true;
        if (phase == "SecondWaveCleared")
        {
            return;
        }
        mRetryPhase = "VillageWave2WestMist";
        for (const auto& member : PartyMembers())
        {
            if (auto* actor = member.Resolve())
            {
                LimitToApproach(*actor);
            }
        }
        mPlayer->SetPosition(Vector3(-1.5f, 0, -11.f));
        toy::kit::FaceTowardPointXZ(*mPlayer, PackCenter());
        if (auto* camera = mPlayer->GetOrbitCamera())
        {
            camera->InheritView(Vector3(-1.5f, 15.f, -19.f), Vector3(-1.5f, 1.f, -9.f));
        }
    }
    // 発見前は霧だけを配置し、仲間の索敵や範囲攻撃で先に倒せないようにする。
    if (phase.ends_with("Mist") && !mPackMist.Resolve())
    {
        if (auto* mist = PlayParticle("HiddenPackMist", PackCenter()))
        {
            mPackMist = mist->GetHandle();
        }
    }
    if (phase == "SecondWaveCleared" && !mProgress->SecondWaveCleared())
    {
        for (const auto& member : PartyMembers())
        {
            if (auto* actor = member.Resolve())
            {
                ConstrainToPlayArea(*actor);
            }
        }
        mProgress->ClearSecondWave();
        mRetryPhase.clear();
    }
}

} // namespace onitaiji
