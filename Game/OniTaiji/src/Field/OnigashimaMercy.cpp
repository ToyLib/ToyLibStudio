#include "OnigashimaScene.h"
#include "Animation/AnimationPlayer.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>

namespace onitaiji
{
namespace
{
// 攻撃判定を出さず、選択中は振り上げた瞬間の姿勢を保つ。
void HoldPose(toy::SkeletalMeshComponent& skin, const char* name, float seconds)
{
    auto* motion = skin.Animation();
    const int clip = motion->Find(name);
    if (clip >= 0)
    {
        if (motion->CurrentClip() != clip)
        {
            motion->Play(clip);
        }
        motion->Pause();
        motion->Seek(seconds);
    }
}
}

void OnigashimaScene::UpdateMercy(float dt)
{
    UpdateSpirit(dt);
    UpdateHandMark(dt);
    auto* shadow = dynamic_cast<toy::kit::Character*>(PlacedPrefab("Magakage").Resolve());
    auto* actor = shadow ? shadow->GetActorHandle().Resolve() : nullptr;
    auto* dark = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    auto* hero = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    if (!dark || !hero)
    {
        return;
    }

    auto* camera = GetApp()->GetCameraManager();
    const auto& phase = Phases().Current();
    const bool raising = phase == "IslandAltarMercyRaise";
    if (!mIslandView)
    {
        mPlayer->CancelAttack();
        mPlayer->ReleaseTarget();
        if (auto* defeated = mArenaBoss.Resolve())
        {
            defeated->SetVisible(false);
        }
        ApplyNameBoardDistance({.maxDistance = 1.f});
        AssembleOnTrail();
        DressShadow(*dark);
        for (auto* body : {mPlayer, shadow})
        {
            auto point = mCalamityLanding + Vector3(0, 0, body == shadow ? 4.5f : 7.5f);
            SnapToTop(point);
            body->SetCollisionEnabled(false);
            if (auto* gravity = body->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
            body->SetPosition(point);
        }
        toy::kit::FaceTowardPointXZ(*mPlayer, shadow->GetPosition());
        toy::kit::FaceTowardPointXZ(*shadow, mPlayer->GetPosition());
        PlaceSpectators();
        const auto focus = mCalamityLanding + Vector3(0, 1.85f, 6);
        mIslandView = camera->BeginTemporaryView(focus + Vector3(6.8f, .6f, -.6f), focus, raising ? .45f : 0.f);
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    constexpr float kRaiseDuration = 1.8f;
    mRaiseTime = raising ? std::min(kRaiseDuration, mRaiseTime + dt) : kRaiseDuration;
    HoldPose(*dark, "Armature_RPG|dead", std::min(.4f, mRaiseTime * .5f));
    if (phase == "IslandAltarMercySheathe")
    {
        mSheatheTime = std::min(1.92f, mSheatheTime + dt);
        HoldPose(*hero, "Armature_RPG|sheathe", mSheatheTime);
        return;
    }
    const float t = std::clamp((mRaiseTime - .45f) / 1.2f, 0.f, 1.f);
    HoldPose(*hero, "Armature_RPG|pumpSS", .17f * t * t * (3.f - 2.f * t));
    if (raising && mRaiseTime >= kRaiseDuration)
    {
        EmitSignal("OniTaiji.BladeRaised");
    }
}
}
