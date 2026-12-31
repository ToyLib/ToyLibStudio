#include "OnigashimaScene.h"
#include "../Audio/CombatSound.h"
#include "../Audio/EventSound.h"
#include "Animation/AnimationPlayer.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
namespace
{
float Ease(float t)
{
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

void Pose(toy::kit::Character& actor, const char* motion)
{
    if (const auto* player = actor.MotionPlayer())
    {
        const int clip = player->Find(motion);
        if (clip >= 0)
        {
            actor.CrossFadeAnimation(clip, .12f);
        }
    }
}
}

bool OnigashimaScene::PrepareRupture()
{
    const auto& phase = Phases().Current();
    const bool risen = phase == "IslandAltarCalamity";
    auto* seal = PlacedActor("IslandSeal").Resolve();
    auto* bonds = PlacedActor("AltarBonds").Resolve();
    auto* calamity = PlacedActor("IslandCalamity").Resolve();
    if (!seal || !bonds || !calamity || !seal->GetComponent<toy::MeshComponent>() ||
        !bonds->GetComponent<toy::MeshComponent>() || !calamity->GetComponent<toy::MeshComponent>())
    {
        return false;
    }
    mSealOrigin = seal->GetPosition();
    seal->GetComponent<toy::MeshComponent>()->SetVisible(!risen);
    bonds->GetComponent<toy::MeshComponent>()->SetVisible(IsThirdAct(phase) && !risen);
    calamity->GetComponent<toy::MeshComponent>()->SetVisible(risen);
    return true;
}

bool OnigashimaScene::NearBonds() const
{
    const auto* altar = PlacedActor("OniAltar").Resolve();
    return mPlayer && altar && toy::kit::NearXZ(mPlayer->GetPosition(),
        altar->GetPosition() + Vector3(0, 0, 3.5f), 2.4f);
}

void OnigashimaScene::UpdateRupture(float dt, toy::kit::Character& grandfather)
{
    const auto altar = PlacedActor("OniAltar").Resolve()->GetPosition();
    auto* calamity = PlacedActor("IslandCalamity").Resolve();
    auto* master = PlacedPrefab("AltarMaster").Resolve();
    const auto regroup = [&]
    {
        Vector3 safe = altar + Vector3(-4, 0, 4);
        SnapToTop(safe);
        grandfather.SetPosition(safe);
        toy::kit::FaceTowardPointXZ(grandfather, mSealOrigin);
        toy::kit::FaceTowardPointXZ(*mPlayer, mSealOrigin);
        if (master)
        {
            toy::kit::FaceTowardPointXZ(*master, mSealOrigin);
        }
    };
    const float previous = mRuptureTime;
    mRuptureTime += dt;
    const float t = mRuptureTime;
    if (Phases().Current() == "IslandAltarCalamity")
    {
        if (previous == 0.f)
        {
            regroup();
        }
        calamity->SetPosition(mSealOrigin + Vector3::UnitY * (.24f * std::sin(1.6f * t)));
        return;
    }

    auto* camera = GetApp()->GetCameraManager();
    auto* bonds = PlacedActor("AltarBonds").Resolve();
    auto* seal = PlacedActor("IslandSeal").Resolve();
    const auto knot = altar + Vector3(0, 2.6f, .9f);
    const auto close = knot + Vector3(-4.6f, .8f, 5);
    if (previous == 0.f)
    {
        mIslandView = camera->BeginTemporaryView(close, knot, .65f);
        mRescueStart = mPlayer->GetPosition();
        mPlayer->SetCollisionEnabled(false);
        if (auto* gravity = mPlayer->Gravity())
        {
            gravity->SetTickEnabled(false);
        }
        Pose(*mPlayer, "Armature_RPG|walk");
    }
    const auto step = altar + Vector3(.65f, 1.2f, 1.55f);
    if (t < 4.f)
    {
        mPlayer->SetPosition(Vector3::Lerp(mRescueStart, step, Ease(t / 1.2f)));
        toy::kit::FaceTowardPointXZ(*mPlayer, knot);
    }
    if (previous < 1.2f && t >= 1.2f)
    {
        Pose(*mPlayer, "Armature_RPG|guard");
    }
    if (previous < 2.f && t >= 2.f)
    {
        sound::kGlow.Play(GetApp());
        PlayParticle("PeachLife", knot);
    }
    if (t >= 2.f && previous < 2.6f)
    {
        bonds->SetPosition(altar - Vector3::UnitY * (1.5f * Ease((t - 2.f) / .6f)));
    }
    if (previous < 2.6f && t >= 2.6f)
    {
        bonds->GetComponent<toy::MeshComponent>()->SetVisible(false);
        Pose(*mPlayer, "Armature_RPG|standSS");
        sound::kIslandRumble.Play(GetApp());
    }

    // 視点が祭壇を離れたところで二人を石段の外へ退避させる。
    if (previous < 4.f && t >= 4.f)
    {
        mPlayer->SetCollisionEnabled(true);
        if (auto* gravity = mPlayer->Gravity())
        {
            gravity->SetTickEnabled(true);
        }
        AssembleOnTrail();
        regroup();
    }
    const float rise = Ease((t - 5.6f) / 3.8f);
    if (t >= 2.6f)
    {
        const float pan = Ease((t - 2.6f) / 1.35f);
        const float shake = (.08f + .19f * Ease((t - 4.5f) / .7f)) * (1.f - rise);
        const Vector3 offset(std::sin(t * 41) * shake, std::sin(t * 53) * shake, 0);
        const auto eye = mSealOrigin + Vector3(3, 7, 14 + 12 * rise);
        const auto target = mSealOrigin + Vector3(0, 8.7f + 1.8f * rise, 3);
        camera->RetargetTemporaryView(mIslandView, Vector3::Lerp(close, eye, pan) + offset,
                                      Vector3::Lerp(knot, target, pan), 0.f);
    }
    if (previous < 5.f && t >= 5.f)
    {
        sound::kSealBreak.Play(GetApp());
        PlayParticle("ShadowBurst", mSealOrigin + Vector3(0, 8.7f, 3), 4.f);
    }
    if (t >= 5.f && previous < 6.4f)
    {
        seal->SetPosition(mSealOrigin - Vector3::UnitY * (16.f * Ease((t - 5.f) / 1.4f)));
        seal->GetComponent<toy::MeshComponent>()->SetVisible(t < 6.4f);
    }
    if (t >= 5.6f)
    {
        calamity->SetPosition(mSealOrigin - Vector3::UnitY * (18.f * (1.f - rise)));
        calamity->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    if (previous < 8.8f && t >= 8.8f)
    {
        sound::kRoar.Play(GetApp());
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    if (t >= 11.5f)
    {
        camera->CancelTemporaryView(mIslandView);
        mIslandView = 0;
        mRuptureTime = 0.f;
        EmitSignal("OniTaiji.CalamityRisen");
    }
}
} // namespace onitaiji
