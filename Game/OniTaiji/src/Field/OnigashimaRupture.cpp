#include "KitCutscene/ShotSequence.h"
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
    const bool risen = IsCalamityPhase(phase);
    auto* seal = PlacedActor("IslandSeal").Resolve();
    auto* bonds = PlacedActor("AltarBonds").Resolve();
    auto* calamity = PlacedActor("IslandCalamity").Resolve();
    if (!seal || !bonds || !calamity || !seal->GetComponent<toy::MeshComponent>() ||
        !bonds->GetComponent<toy::MeshComponent>() || !calamity->GetComponent<toy::MeshComponent>())
    {
        return false;
    }
    const auto& spawners = GetSceneLayoutDesc()->spawners;
    const auto spawn = std::ranges::find(spawners, "Calamity", &toy::kit::SpawnerDesc::id);
    if (spawn == spawners.end() || spawn->points.empty())
    {
        return false;
    }
    mCalamityLanding = spawn->points.front().position;
    if (!SnapToTop(mCalamityLanding))
    {
        return false;
    }
    auto* core = PlacedActor("CalamityCore").Resolve();
    if (!core || !core->GetComponent<toy::MeshComponent>())
    {
        return false;
    }
    auto* mark = PlacedActor("HandMark").Resolve();
    if (!mark || !mark->GetComponent<toy::MeshComponent>())
    {
        return false;
    }
    mark->GetComponent<toy::MeshComponent>()->SetVisible(false);
    mCoreStart = mCalamityLanding + Vector3(0, 3, 0);
    core->GetComponent<toy::MeshComponent>()->SetVisible(false);
    mSealOrigin = seal->GetPosition();
    seal->GetComponent<toy::MeshComponent>()->SetVisible(!risen);
    bonds->GetComponent<toy::MeshComponent>()->SetVisible(IsThirdAct(phase) && !risen);
    calamity->GetComponent<toy::MeshComponent>()->SetVisible(phase == "IslandAltarCalamity");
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
    const float previous = mRuptureTime;
    mRuptureTime += dt;
    const float t = mRuptureTime;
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
        Vector3 safe = altar + Vector3(-4, 0, 4);
        SnapToTop(safe);
        grandfather.SetPosition(safe);
        toy::kit::FaceTowardPointXZ(grandfather, mSealOrigin);
        if (auto* master = PlacedPrefab("AltarMaster").Resolve())
        {
            toy::kit::FaceTowardPointXZ(*master, mSealOrigin);
        }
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
        // 降下カットへ視点を引き継ぎ、一瞬だけ追従視点に戻るのを防ぐ。
        EmitSignal("OniTaiji.CalamityRisen");
    }
}

void OnigashimaScene::UpdateCalamity(float dt)
{
    const bool direct = Phases().Current() != "IslandAltarCalamity";
    auto* camera = GetApp()->GetCameraManager();
    constexpr float kDuration = 6.f;
    if (mDescentTime == 0.f)
    {
        // 師匠戦で倒れた仲間も合流し、二人を広場の外へ逃がす。
        RallyGuardians();
        for (const auto* id : {"Grandfather", "AltarMaster"})
        {
            if (auto* guest = PlacedPrefab(id).Resolve())
            {
                Vector3 safe(std::string_view(id) == "Grandfather" ? -10.f : 10.f, 0, -6);
                SnapToTop(safe);
                guest->SetPosition(safe);
                toy::kit::FaceTowardPointXZ(*guest, mPlayer->GetPosition());
            }
        }
        if (!direct)
        {
            const auto eye = mSealOrigin + Vector3(3, 7, 26);
            const auto target = mSealOrigin + Vector3(0, 9, 0);
            if (mIslandView)
            {
                camera->RetargetTemporaryView(mIslandView, eye, target, .4f);
            }
            else
            {
                mIslandView = camera->BeginTemporaryView(eye, target, .4f);
            }
            sound::kDarkMist.Play(GetApp());
        }
    }
    const float previous = mDescentTime;
    mDescentTime += dt;
    if (direct)
    {
        return;
    }
    auto* shadow = PlacedActor("IslandCalamity").Resolve();
    const auto& landing = mCalamityLanding;
    const float progress = Ease((mDescentTime - 1.f) / 4.f);
    const float scale = 1.f - .6f * progress;
    auto point = Vector3::Lerp(mSealOrigin, landing, progress);
    point.y += 28.f * progress * (1.f - progress);
    shadow->SetPosition(point);
    shadow->SetScale(scale);
    if (mDescentTime >= .4f)
    {
        const auto target = point + Vector3(0, 9 * scale, 0);
        const auto eye = Vector3::Lerp(mSealOrigin + Vector3(3, 7, 26), landing + Vector3(0, 5, 17), progress);
        camera->RetargetTemporaryView(mIslandView, eye, target, 0.f);
    }
    if (previous < 5.f && mDescentTime >= 5.f)
    {
        PlayParticle("ShadowBurst", landing, 3.f);
        sound::kIslandRumble.Play(GetApp());
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    if (mDescentTime >= kDuration)
    {
        shadow->GetComponent<toy::MeshComponent>()->SetVisible(false);
        camera->CancelTemporaryView(mIslandView);
        mIslandView = 0;
        EmitSignal("OniTaiji.CalamityLanded");
    }
}

bool OnigashimaScene::IsCalamityPhase(std::string_view phase)
{
    return phase == "IslandAltarCalamity" || phase == "IslandAltarBattle" ||
        phase == "IslandAltarTransform" || phase == "IslandAltarAwakened" ||
        phase.starts_with("IslandAltarCore") || phase.starts_with("IslandAltarFinal") ||
        phase.starts_with("IslandAltarMercy");
}

void OnigashimaScene::UpdateTransformation(float dt)
{
    auto* form = dynamic_cast<toy::kit::Character*>(PlacedPrefab("UnfoldingCalamity").Resolve());
    if (!form)
    {
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mTransformation.Started())
    {
        const auto origin = mHasTransformPose ? mTransformOrigin : mCalamityLanding;
        const auto center = origin + Vector3(0, 3.6f, 0);
        const auto forward = Vector3::Transform(Vector3::UnitZ, mTransformRotation);
        const auto side = Vector3::Transform(Vector3::UnitX, mTransformRotation);
        if (!mHasTransformPose)
        {
            // F9 から変身演出に直接入った場合だけ初期陣形を用意する。
            AssembleOnTrail();
        }
        form->SetCollisionEnabled(false);
        form->SetPosition(origin);
        form->SetRotation(mTransformRotation);
        form->PlayAnimationOnce(mUnfurlClip, 0);
        sound::kSealBreak.Play(GetApp());
        PlayParticle("ShadowBurst", center, 2.5f);
        const auto world = [&](const std::array<float, 3>& local)
        {
            return center + side * local[0] + Vector3::UnitY * local[1] + forward * local[2];
        };
        toy::kit::cutscene::AppendShots(mTransformation, mDirection.cuts.at("Unfold"), world, {
            {"Rumble", [this]()
            {
                sound::kIslandRumble.Play(GetApp());
            }},
            {"Roar", [this, origin]()
            {
                sound::kRoar.Play(GetApp());
                PlayParticle("ShadowWave", origin, 2.f);
            }}
        });
    }
    if (mTransformation.Update(dt, *camera, mIslandView))
    {
        camera->CancelTemporaryView(mIslandView);
        mIslandView = 0;
        EmitSignal("OniTaiji.WingsOpen");
    }
}
} // namespace onitaiji
