#include "KitScenario/Cutscene/ShotSequence.h"
#include "../Audio/CombatSound.h"
#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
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
    const Vector3 center(0, 0, -2);
    if (!mBoss.mBossReady)
    {
        JoinDefenders();
        RestoreDefenders();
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
        mBoss.mBossReady = true;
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
    const auto& cut = mDirection.cuts.at("ShadowOni");
    const auto& shot = cut.shots.at(0);
    const auto eye = toy::kit::cutscene::ShotOffset(shot.eye);
    const float start = cut.cues.at("Start");
    const float settle = cut.cues.at("Settle");
    if (!mBoss.mCut.Started())
    {
        DressShadowOni(*oni);
        oni->SetCollisionEnabled(false);
        toy::kit::FaceTowardPointXZ(*oni, mPlayer->GetPosition());
        PlayParticle("ShadowWave", center);
        PlayIslandRumble();
        mBoss.mCut.Shot(eye, center, shot.blend);
        toy::kit::cutscene::Cutscene motion, events;
        motion.Follow(shot.duration, [oni, center, eye, start, settle,
            duration = shot.duration, offset = toy::kit::cutscene::ShotOffset(shot.target)](float progress)
        {
            const float time = progress * duration;
            const float t = std::clamp((time - start) / (settle - start), 0.f, 1.f);
            const float rise = t * t * (3.f - 2.f * t);
            oni->SetPosition(center + Vector3(0, -9.f * (1.f - rise), 0));
            const float shake = .13f * std::sin(49.f * time) * (1.f - rise);
            return std::pair{eye + Vector3(0, shake, 0), center + offset * rise};
        });
        const float roar = cut.cues.at("Roar");
        events.Wait(roar).Do([this]() { sound::kRoar.Play(GetApp()); });
        mBoss.mCut.Parallel({motion, events});
    }
    if (mBoss.mCut.Update(dt, *camera, mBoss.mView))
    {
        PlayArrivalDialogue("ShadowOni");
    }
}

} // namespace onitaiji
