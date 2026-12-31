#include "VillageScene.h"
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
        if (mDeparture.mView)
        {
            const auto state = GetApp()->GetCameraManager()->UpdateTemporaryView(mDeparture.mView, dt);
            if (state == toy::CameraManager::ViewState::Restored || state == toy::CameraManager::ViewState::Inactive)
            {
                mDeparture.mView = 0;
            }
        }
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
        if (auto* orbit = mPlayer->GetOrbitCamera())
        {
            orbit->InheritView(hero + Vector3(0, 4, 7), hero + Vector3(0, 1, 0));
        }
        if (mDeparture.mView)
        {
            camera->ReturnTemporaryView(mDeparture.mView, 1.f);
        }
        mWalkReady = true;
        return;
    }
    HoldSheathedPose();
    if (alone)
    {
        mAloneTime += dt;
        if (mAloneTime >= 2.5f)
        {
            EmitSignal("OniTaiji.MorningWalk");
            return;
        }
    }
    if (!mDeparture.mView)
    {
        if (phase == "VillageReturnMorning" && mFarewellStarted)
        {
            return;
        }
        mDeparture.mView = camera->BeginTemporaryView(alone ? hero + Vector3(2, 3, -5) : group->position,
                                                     alone ? start + Vector3(0, 1, 1) : focus, 0.f);
    }
    if (phase != "VillageReturnMorningSendoff")
    {
        camera->UpdateTemporaryView(mDeparture.mView, dt);
        return;
    }

    const float before = mSendoffTime;
    mSendoffTime += dt;
    const auto crossed = [&](float time) { return before < time && mSendoffTime >= time; };
    const auto shot = [&](const Vector3& eye, const Vector3& target, float duration)
    {
        camera->RetargetTemporaryView(mDeparture.mView, eye, target, duration);
    };
    if (crossed(.35f))
    {
        sound::kBirdCry.Play(GetApp());
        bird->PlayAnimation(mSecondWave.mGlideClip);
        toy::kit::FaceDirectionXZ(*bird, Vector3(-.65f, 0, 1));
        shot(hero + Vector3(3, 3, -2), birdStart + Vector3(-2, 3, 4), 1.4f);
    }
    if (mSendoffTime >= .35f && before < 3.35f)
    {
        const float t = std::min(1.f, (mSendoffTime - .35f) / 3.f);
        bird->SetPosition(birdStart + Vector3(-12*t*t, 12*t, 17*t*t));
        toy::kit::FaceTowardPointXZ(*mPlayer, bird->GetPosition());
        if (crossed(.9f))
        {
            sound::kWing.Play(GetApp());
        }
        if (t >= 1.f)
        {
            bird->SetVisible(false);
        }
    }
    if (crossed(3.f))
    {
        shot(hero + Vector3(-1, 3, 0), monkeyStart + Vector3(1, 1, 3), .75f);
    }
    if (crossed(3.7f))
    {
        sound::kMonkeyCry.Play(GetApp());
        monkey->PlayAnimation(mThirdWave.mMonkeyRun);
    }
    if (mSendoffTime >= 3.7f && before < 7.7f)
    {
        const float t = std::min(1.f, (mSendoffTime - 3.7f) / 4.f);
        const float leap = std::clamp((t - .25f) * 4.f, 0.f, 1.f);
        monkey->SetPosition(monkeyStart + Vector3(13*t*t, 4.f*leap*(1.f-leap), 10*t));
        toy::kit::FaceDirectionXZ(*monkey, Vector3(2.6f*t, 0, 1));
        if (mSendoffTime < 6.f)
        {
            toy::kit::FaceTowardPointXZ(*mPlayer, monkey->GetPosition());
        }
        if (t >= 1.f)
        {
            monkey->SetVisible(false);
        }
    }
    if (crossed(6.f))
    {
        shot(hero + Vector3(2, 2.4f, -3), start + Vector3(0, .95f, 1), .8f);
        toy::kit::FaceTowardPointXZ(*mPlayer, start);
    }
    if (crossed(7.f))
    {
        toy::kit::FaceDirectionXZ(*dog, Vector3::UnitZ);
        dog->PlayAnimation(mRun.mRunClip);
    }
    if (mSendoffTime >= 7.f)
    {
        const float run = std::clamp(mSendoffTime - 7.f, 0.f, 1.15f) + std::max(0.f, mSendoffTime - 10.6f);
        dog->SetPosition(start + Vector3(0, 0, run * 4.6f));
    }
    if (crossed(8.15f))
    {
        toy::kit::FaceTowardPointXZ(*dog, hero);
        dog->PlayAnimation(mRun.mIdleClip);
        shot(dog->GetPosition() + Vector3(1.3f, 1.6f, -3.6f), dog->GetPosition() + Vector3(0, 1, 0), .6f);
    }
    if (crossed(9.f))
    {
        dog->PlayAnimationOnce(mRun.mBarkClip, mRun.mIdleClip);
        sound::kBark.Play(GetApp());
    }
    if (crossed(10.6f))
    {
        toy::kit::FaceDirectionXZ(*dog, Vector3::UnitZ);
        dog->PlayAnimation(mRun.mRunClip);
        shot(hero + Vector3(2, 3, -5), start + Vector3(0, 1, 1), 1.65f);
    }
    if (mSendoffTime >= 14.f)
    {
        EmitSignal("OniTaiji.GuardiansDeparted");
    }
    camera->UpdateTemporaryView(mDeparture.mView, dt);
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
        mDeparture.mView = camera->BeginTemporaryView(Vector3(4, 3.3f, 8.5f), Vector3(0, 1.45f, .5f), 0.f);
    }
    if (auto* panel = Hud().Panel("PlayerStatus"))
    {
        panel->SetVisible(false);
    }
    const float before = mPeachHomeTime;
    mPeachHomeTime += dt;
    constexpr float kWalkEnd{5.f};
    const float t = std::min(1.f, mPeachHomeTime / kWalkEnd);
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
    motion->Seek(t < 1.f ? std::fmod(mPeachHomeTime, 2.5f) : 2.49f);
    // 歩幅に合わせて桃を上下させ、足を止めたら二人にそっと差し出す。
    const float show = std::clamp((mPeachHomeTime - kWalkEnd) / 1.35f, 0.f, 1.f);
    const float bob = t < 1.f ? .04f * std::sin(16.f * Math::Pi * t) : 0.f;
    peach->SetPosition(hero + Vector3(0, 1.19f + bob, .64f) +
                       Vector3(0, .09f, .12f) * (show * show * (3.f - 2.f * show)));
    if (before < 4.f && mPeachHomeTime >= 4.f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, Vector3(5.65f, 3.05f, 2.1f),
                                      Vector3(0, 1.6f, 4.1f), 1.6f);
    }
    camera->UpdateTemporaryView(mDeparture.mView, dt);
}
} // namespace onitaiji
