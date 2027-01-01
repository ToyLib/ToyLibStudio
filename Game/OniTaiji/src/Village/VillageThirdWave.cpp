#include "KitScenario/Cutscene/ShotSequence.h"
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
    const auto& cut = mDirection.cuts.at("Sarukichi");
    const auto& shot = cut.shots.at(0);
    const auto eye = toy::kit::cutscene::ShotOffset(shot.eye);
    const float start = cut.cues.at("Start");
    const float settle = cut.cues.at("Settle");
    if (!mThirdWave.mCut.Started())
    {
        RestoreDefenders();
        mProgress->ClearSecondWave();
        mDefense.mDefenders.Deploy("VillageHisui");
        mPlayer->SetPosition(Vector3(-1.8f, 0, -9.f));
        toy::kit::FaceTowardPointXZ(*mPlayer, goal);
        monkey->SetCollisionEnabled(false);
        monkey->PlayAnimation(mThirdWave.mMonkeyRun);
        sound::kMonkeyCry.Play(GetApp());
        SetRiftVisible(true);
        mThirdWave.mCut.Shot(eye, monkey->GetPosition(), shot.blend);
        toy::kit::cutscene::Cutscene motion, events;
        motion.Follow(shot.duration, [monkey, goal, eye, start, settle,
            duration = shot.duration, offset = toy::kit::cutscene::ShotOffset(shot.target)](float progress)
        {
            const float time = progress * duration;
            const float t = std::clamp((time - start) / (settle - start), 0.f, 1.f);
            monkey->SetPosition(goal + Vector3(-1.8f, 0, 13.f) * (1.f - t));
            if (t < 1.f)
            {
                toy::kit::FaceTowardPointXZ(*monkey, goal);
            }
            return std::pair{eye, monkey->GetPosition() + offset};
        });
        events.Wait(settle).Do([this, monkey, goal]()
        {
            monkey->SetPosition(goal);
            monkey->PlayAnimation(mThirdWave.mMonkeyIdle);
            toy::kit::FaceTowardPointXZ(*monkey, mPlayer->GetPosition());
            PlayParticle("PeachPurify", goal);
        });
        mThirdWave.mCut.Parallel({motion, events});
    }
    if (mThirdWave.mCut.Update(dt, *camera, mThirdWave.mView))
    {
        PlayArrivalDialogue("Sarukichi");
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

void VillageScene::JoinDefenders()
{
    // 再挑戦・直接開始時にも三人を揃える。
    mDefense.mDefenders.Deploy("VillageHisui");
    mDefense.mDefenders.Deploy("VillageSarukichi");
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
    if (phase == "VillageWave3Purified" && mThirdWave.mRiftBeasts.TryClear())
    {
        EmitSignal("OniTaiji.PackDefeated");
    }
}

} // namespace onitaiji
