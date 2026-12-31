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
    auto* camera = GetApp()->GetCameraManager();
    auto* bonds = PlacedActor("AltarBonds").Resolve();
    auto* seal = PlacedActor("IslandSeal").Resolve();
    const auto knot = altar + Vector3(0, 2.6f, .9f);
    const auto& cut = mDirection.cuts.at("Rupture");
    const auto& first = cut.shots.at(0);
    const auto& second = cut.shots.at(1);
    const float guard = cut.cues.at("Guard");
    const float untie = cut.cues.at("Untie");
    const float rescue = cut.cues.at("Rescue");
    const float fracture = cut.cues.at("Break");
    const float emerge = cut.cues.at("Rise");
    const float roar = cut.cues.at("Roar");
    if (mIslandCut.BeginPhase(Phases().Current()))
    {
        toy::kit::cutscene::StageShot(mIslandCut, first, knot);
        mRescueStart = mPlayer->GetPosition();
        mPlayer->SetCollisionEnabled(false);
        if (auto* gravity = mPlayer->Gravity())
        {
            gravity->SetTickEnabled(false);
        }
        Pose(*mPlayer, "Armature_RPG|walk");
        mIslandCut.Wait(guard).Do([this]() { Pose(*mPlayer, "Armature_RPG|guard"); })
            .Wait(untie - guard).Do([this, knot]()
        {
            sound::kGlow.Play(GetApp());
            PlayParticle("PeachLife", knot);
        }).Tween(first.duration - untie, [bonds, altar](float t)
        {
            bonds->SetPosition(altar - Vector3::UnitY * (1.5f * Ease(t)));
        }).Do([this, bonds]()
        {
            bonds->GetComponent<toy::MeshComponent>()->SetVisible(false);
            Pose(*mPlayer, "Armature_RPG|standSS");
            sound::kIslandRumble.Play(GetApp());
        }).Wait(rescue - first.duration).Do([this, altar, &grandfather]()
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
        }).Wait(fracture - rescue).Do([this]()
        {
            sound::kSealBreak.Play(GetApp());
            PlayParticle("ShadowBurst", mSealOrigin + Vector3(0, 8.7f, 3), 4.f);
        }).Wait(roar - fracture).Do([this]() { sound::kRoar.Play(GetApp()); })
            .Wait(cut.Duration() - roar);
    }
    const bool finished = mIslandCut.Update(dt, *camera, mIslandView);
    const float t = mIslandCut.Elapsed();
    const auto step = altar + Vector3(.65f, 1.2f, 1.55f);
    if (t < rescue)
    {
        mPlayer->SetPosition(Vector3::Lerp(mRescueStart, step, Ease(t / guard)));
        toy::kit::FaceTowardPointXZ(*mPlayer, knot);
    }
    const float rise = Ease((t - emerge) / 3.8f);
    if (t >= first.duration)
    {
        const float pan = second.blend > 0.f ? Ease((t - first.duration) / second.blend) : 1.f;
        const float shake = (.08f + .19f * Ease((t - 4.5f) / .7f)) * (1.f - rise);
        const Vector3 offset(std::sin(t * 41) * shake, std::sin(t * 53) * shake, 0);
        const auto eye = mSealOrigin + toy::kit::cutscene::ShotOffset(second.eye) + Vector3(0, 0, 12 * rise);
        const auto target = mSealOrigin + toy::kit::cutscene::ShotOffset(second.target) + Vector3(0, 1.8f * rise, 0);
        camera->RetargetTemporaryView(mIslandView, Vector3::Lerp(knot + toy::kit::cutscene::ShotOffset(first.eye), eye, pan) + offset,
                                      Vector3::Lerp(knot + toy::kit::cutscene::ShotOffset(first.target), target, pan), 0.f);
    }
    if (t >= fracture)
    {
        const float sink = Ease((t - fracture) / 1.4f);
        seal->SetPosition(mSealOrigin - Vector3::UnitY * (16.f * sink));
        seal->GetComponent<toy::MeshComponent>()->SetVisible(sink < 1.f);
    }
    if (t >= emerge)
    {
        calamity->SetPosition(mSealOrigin - Vector3::UnitY * (18.f * (1.f - rise)));
        calamity->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    if (finished)
    {
        // 降下カットへ視点を引き継ぎ、一瞬だけ追従視点に戻るのを防ぐ。
        EmitSignal("OniTaiji.CalamityRisen");
    }
}

void OnigashimaScene::UpdateCalamity(float dt)
{
    const bool direct = Phases().Current() != "IslandAltarCalamity";
    auto* camera = GetApp()->GetCameraManager();
    const auto& cut = mDirection.cuts.at("Descent");
    const auto& shot = cut.shots.at(0);
    const float start = cut.cues.at("Start");
    const float land = cut.cues.at("Land");
    if (!mDescentReady)
    {
        mDescentReady = true;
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
    }
    if (direct)
    {
        return;
    }
    if (mIslandCut.BeginPhase(Phases().Current()))
    {
        toy::kit::cutscene::StageShot(mIslandCut, shot, mSealOrigin);
        sound::kDarkMist.Play(GetApp());
        mIslandCut.Wait(land).Do([this]()
        {
            PlayParticle("ShadowBurst", mCalamityLanding, 3.f);
            sound::kIslandRumble.Play(GetApp());
        }).Wait(cut.Duration() - land);
    }
    const bool finished = mIslandCut.Update(dt, *camera, mIslandView);
    auto* shadow = PlacedActor("IslandCalamity").Resolve();
    const auto& landing = mCalamityLanding;
    const float progress = Ease((mIslandCut.Elapsed() - start) / (land - start));
    const float scale = 1.f - .6f * progress;
    auto point = Vector3::Lerp(mSealOrigin, landing, progress);
    point.y += 28.f * progress * (1.f - progress);
    shadow->SetPosition(point);
    shadow->SetScale(scale);
    if (mIslandCut.Elapsed() >= shot.blend)
    {
        const auto target = point + toy::kit::cutscene::ShotOffset(shot.target) * scale;
        const auto eye = Vector3::Lerp(mSealOrigin + toy::kit::cutscene::ShotOffset(shot.eye), landing + Vector3(0, 5, 17), progress);
        camera->RetargetTemporaryView(mIslandView, eye, target, 0.f);
    }
    if (finished)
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
