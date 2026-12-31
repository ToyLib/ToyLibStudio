#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitCore/Audio.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

void VillageScene::DressShadowOni(toy::kit::Character& oni)
{
    if (auto* skin = oni.GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>())
    {
        skin->SetContourColor(Vector3(.38f, .035f, .55f));
        skin->SetGlowColor(Vector3(.07f, .005f, .16f));
        skin->SetOpacity(.86f);
    }
}

void VillageScene::UpdateShadowOni(float dt)
{
    const auto& phase = Phases().Current();
    if (phase == "ShadowOniDefeated")
    {
        if (!mProgress->ShadowOniDefeated() || !mBossReady)
        {
            JoinDefenders();
            for (const auto& member : PartyMembers())
            {
                if (auto* actor = member.Resolve())
                {
                    ConstrainToPlayArea(*actor);
                    if (!mProgress->ShadowOniDefeated())
                    {
                        PlayParticle("PeachPurify", actor->GetPosition());
                    }
                }
            }
            mProgress->DefeatShadowOni();
            mRetryPhase.clear();
            mBossReady = true;
        }
        return;
    }

    const Vector3 center(0, 0, -2);
    if (!mBossReady)
    {
        JoinDefenders();
        mProgress->ClearThirdWave();
        mRetryPhase = "VillageWaveBoss";
        int slot{};
        for (const auto& member : PartyMembers())
        {
            if (auto* actor = member.Resolve())
            {
                LimitToApproach(*actor);
                const float x = (slot % 2 ? 1.f : -1.f) * (slot < 2 ? 1.2f : 3.6f);
                actor->SetPosition(Vector3(x, 0, slot < 2 ? -13.f : -12.f));
                toy::kit::FaceTowardPointXZ(*actor, center);
                ++slot;
            }
        }
        if (auto* orbit = mPlayer->GetOrbitCamera())
        {
            orbit->InheritView(Vector3(-1.f, 14.f, -21.f), Vector3(0, 3.f, -6.f));
        }
        mBossReady = true;
    }
    if (phase != "ThirdWaveCleared")
    {
        return;
    }
    auto* oni = dynamic_cast<toy::kit::Character*>(PlacedPrefab("RisingOni").Resolve());
    if (!oni)
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const Vector3 eye(0.f, 2.1f, -10.5f);
    if (mOniTime == 0.f)
    {
        DressShadowOni(*oni);
        oni->SetCollisionEnabled(false);
        toy::kit::FaceTowardPointXZ(*oni, mPlayer->GetPosition());
        PlayParticle("ShadowWave", center);
        toy::kit::PlaySE(GetApp(), "Definitions", "SE/IslandRumble.wav", {.volume = .8f});
        mNightView = camera->BeginTemporaryView(eye, center, .45f);
    }
    mOniTime += dt;
    const float t = std::clamp((mOniTime - .55f) / 2.1f, 0.f, 1.f);
    const float rise = t * t * (3.f - 2.f * t);
    oni->SetPosition(center + Vector3(0, -9.f * (1.f - rise), 0));
    if (mNightView)
    {
        const float shake = .13f * std::sin(49.f * mOniTime) * (1.f - rise);
        camera->RetargetTemporaryView(mNightView, eye + Vector3(0, shake, 0),
                                      center + Vector3(0, 4.f * rise, 0), .08f);
        camera->UpdateTemporaryView(mNightView, dt);
    }
}

} // namespace onitaiji
