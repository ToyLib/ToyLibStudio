#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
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

void OnigashimaScene::UpdateFarewell(float dt)
{
    const auto& phase = Phases().Current();
    const bool gone = phase == "IslandAltarMercyFarewellEnd";
    auto* master = PlacedPrefab("AltarMaster").Resolve();
    auto* spirit = PlacedPrefab("RasetsumaruSpirit").Resolve();
    if (!master || (!gone && !spirit))
    {
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mIslandView && Dialogue() && !Dialogue()->IsPlaying())
    {
        // 二人を映すカメラより後ろへ桃太郎と三獣を下げる。
        AssembleOnTrail();
        ApplyNameBoardDistance({.maxDistance = 1.f});
        PlacedActor("HandMark").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        auto center = mCalamityLanding + Vector3(0, 0, 2);
        auto left = center - Vector3(2, 0, 0);
        mSpiritOrigin = center + Vector3(2, 0, 0);
        SnapToTop(left);
        SnapToTop(mSpiritOrigin);
        master->SetPosition(left);
        toy::kit::FaceTowardPointXZ(*master, mSpiritOrigin);
        if (spirit)
        {
            UpdateSpirit(0.f);
            spirit->SetPosition(mSpiritOrigin);
            toy::kit::FaceTowardPointXZ(*spirit, left);
        }
        const auto focus = left + (gone ? Vector3(.45f, 1.75f, 0) : Vector3(2, 1.85f, 0));
        const auto eye = focus + (gone ? Vector3(2, .35f, 4) : Vector3(0, .75f, 7));
        mIslandView = camera->BeginTemporaryView(eye, focus, 0.f);
    }
    auto* hero = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    HoldPose(*hero, "Armature_RPG|sheathe", 1.92f);
    if (!mIslandView)
    {
        return;
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    if (gone)
    {
        mFarewellTime += dt;
        if (mFarewellTime >= 3.6f)
        {
            camera->CancelTemporaryView(mIslandView);
            mIslandView = 0;
            EmitSignal("OniTaiji.OfferDumpling");
        }
        return;
    }
    if (phase != "IslandAltarMercyFarewellFade")
    {
        UpdateSpirit(dt);
        return;
    }

    const float before = mFarewellTime;
    mFarewellTime += dt;
    const float t = std::clamp((mFarewellTime - .6f) / 3.6f, 0.f, 1.f);
    const float fade = t * t * (3.f - 2.f * t);
    UpdateSpirit(dt, 1.f - fade);
    const auto light = mSpiritOrigin + Vector3(0, 1.6f + 2.f * fade, 0);
    if (before < .6f && mFarewellTime >= .6f)
    {
        sound::kGlow.Play(GetApp());
    }
    for (float beat : {.6f, 1.4f, 2.2f, 3.f, 3.8f})
    {
        if (before < beat && mFarewellTime >= beat)
        {
            PlayParticle("PeachLife", light, .8f - .55f * fade);
        }
    }
    if (mFarewellTime >= 4.6f)
    {
        const auto focus = master->GetPosition() + Vector3(.45f, 1.75f, 0);
        camera->RetargetTemporaryView(mIslandView, focus + Vector3(2, .35f, 4), focus, 1.6f);
        mFarewellTime = 0.f;
        EmitSignal("OniTaiji.SpiritDeparted");
    }
}

void OnigashimaScene::UpdateDumpling(float dt)
{
    auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("AltarMaster").Resolve());
    auto* grandpa = PlacedPrefab("Grandfather").Resolve();
    if (!master || !grandpa)
    {
        RequestChange("Title");
        return;
    }
    const bool home = Phases().Current() == "IslandAltarMercyFarewellHome";
    auto* hero = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    HoldPose(*hero, "Armature_RPG|sheathe", 1.92f);
    if ((Dialogue() && Dialogue()->IsPlaying()) || (!home && mDumplingTime > 0.f && !mIslandView))
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mIslandView)
    {
        ApplyNameBoardDistance({.maxDistance = 1.f});
        PlacedActor("HandMark").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        const auto center = mCalamityLanding + Vector3(0, 0, 4);
        const auto place = [&](toy::kit::Prefab* body, float x, float z)
        {
            if (!body)
            {
                return;
            }
            auto point = center + Vector3(x, 0, z);
            SnapToTop(point);
            body->SetPosition(point);
            toy::kit::FaceTowardPointXZ(*body, home ? point + Vector3::UnitZ : center);
        };
        place(mPlayer, home ? 0.f : .85f, 0);
        place(master, home ? -2.f : -.85f, 0);
        place(grandpa, 2.2f, -1);
        place(PlacedPrefab("InumaruCompanion").Resolve(), 1.3f, 1.5f);
        place(PlacedPrefab("SarukichiCompanion").Resolve(), -2.8f, 1.5f);
        place(PlacedPrefab("HisuiCompanion").Resolve(), 3.4f, -1);
        const auto focus = center + Vector3(0, 1.5f, 0);
        if (home)
        {
            mProgress->ReturnFromIsland();
            mIslandView = camera->BeginTemporaryView(focus + Vector3(0, 3, 10), focus, .5f);
        }
        else
        {
            auto* item = CreateActor<toy::Actor>();
            mDumpling = item->GetHandle();
            auto* sweet = item->CreateComponent<toy::PrimitiveComponent>();
            sweet->SetSphere(.13f);
            sweet->SetColor(Vector3(1.f, .83f, .42f));
            sweet->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
            master->PlayAnimationOnce(mInspectArm, mMasterIdle);
            mIslandView = camera->BeginTemporaryView(focus + Vector3(0, .35f, 3.8f), focus, .4f);
        }
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    if (home)
    {
        return;
    }
    auto* item = mDumpling.Resolve();
    const float before = mDumplingTime;
    mDumplingTime += dt;
    const float t = std::clamp((mDumplingTime - .5f) / 1.2f, 0.f, 1.f);
    Matrix4 joint;
    const auto from = hero->BoneWorld("hand_L", joint) ? Vector3::Transform(Vector3::Zero, joint) :
        mPlayer->GetPosition() + Vector3(0, 1.35f, 0);
    // 師匠の左手は独立した手首ボーンがないため、前腕から掌までの距離を使う。
    auto* skin = master->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    const auto to = skin && skin->BoneWorld("Forearm.L", joint) ?
        Vector3::Transform(Vector3(.12f, -.385f, .09f), joint) :
        master->GetPosition() + Vector3(.45f, 1.55f, .22f);
    item->SetPosition(Vector3::Lerp(from, to, t * t * (3.f - 2.f * t)) + Vector3(0, t * (1.f - t), 0));
    if (before < 1.7f && mDumplingTime >= 1.7f)
    {
        if (!bag || !bag->Remove("Kibidango"))
        {
            RequestChange("Title");
            return;
        }
        sound::kGet.Play(GetApp());
        item->GetComponent<toy::PrimitiveComponent>()->SetVisible(false);
    }
}

void OnigashimaScene::UpdateMercy(float dt)
{
    if (Phases().Current() == "IslandAltarMercyFarewellGift" || Phases().Current() == "IslandAltarMercyFarewellHome")
    {
        UpdateDumpling(dt);
        return;
    }
    if (Phases().Current().starts_with("IslandAltarMercyFarewell"))
    {
        UpdateFarewell(dt);
        return;
    }
    UpdateSpirit(dt);
    if (mReleaseTime < 4.f)
    {
        UpdateHandMark(dt);
    }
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
    // 会話中はシナリオ側にカメラを預け、二人の姿勢だけ保つ。
    constexpr float kSheathed = 1.92f;
    if (Dialogue() && Dialogue()->IsPlaying())
    {
        mPlayer->SetDialogueMotionEnabled(true);
        shadow->SetDialogueMotionEnabled(true);
        HoldPose(*dark, "Armature_RPG|dead", .4f);
        HoldPose(*hero, "Armature_RPG|sheathe", kSheathed);
        return;
    }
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
        mShadowOrigin = shadow->GetPosition();
        PlaceSpectators();
        const auto focus = mCalamityLanding + Vector3(0, 1.85f, 6);
        mIslandView = camera->BeginTemporaryView(focus + Vector3(6.8f, .6f, -.6f), focus, raising ? .45f : 0.f);
    }
    camera->UpdateTemporaryView(mIslandView, dt);
    constexpr float kRaiseDuration = 1.8f;
    mRaiseTime = raising ? std::min(kRaiseDuration, mRaiseTime + dt) : kRaiseDuration;
    HoldPose(*dark, "Armature_RPG|dead", std::min(.4f, mRaiseTime * .5f));
    if (phase == "IslandAltarMercyRelease")
    {
        if (mReleaseTime == 0.f)
        {
            mPlayer->SetDialogueMotionEnabled(false);
            shadow->SetDialogueMotionEnabled(false);
        }
        // F9 で直接開始しても、刀を納めた姿から影を迎える。
        HoldPose(*hero, "Armature_RPG|sheathe", kSheathed);
        const float before = mReleaseTime;
        mReleaseTime += dt;
        const auto home = mPlayer->GetPosition();
        const float t = std::clamp((mReleaseTime - .45f) / 1.8f, 0.f, 1.f);
        const float ease = t * t * (3.f - 2.f * t);
        shadow->SetPosition(Vector3::Lerp(mShadowOrigin, home, ease));
        dark->SetOpacity(1.f - ease);
        if (before == 0.f)
        {
            sound::kResonance.Play(GetApp());
            dark->SetContourColor(Vector3(1.f, .72f, .35f));
        }
        if (before < 2.25f && mReleaseTime >= 2.25f)
        {
            shadow->SetVisible(false);
            PlayParticle("PeachLife", home + Vector3(0, 1.55f, 0), .6f);
            auto* mark = PlacedActor("HandMark").Resolve();
            const auto palm = mark->GetPosition();
            camera->RetargetTemporaryView(mIslandView, palm + Vector3(.6f, .5f, -2.5f), palm, .65f);
        }
        if (before < 4.f && mReleaseTime >= 4.f)
        {
            auto* mark = PlacedActor("HandMark").Resolve();
            mark->GetComponent<toy::MeshComponent>()->SetVisible(false);
            sound::kGlow.Play(GetApp());
            PlayParticle("PeachLife", mark->GetPosition(), .28f);
        }
        if (mReleaseTime >= 6.6f)
        {
            camera->CancelTemporaryView(mIslandView);
            mIslandView = 0;
            EmitSignal("OniTaiji.MarkCleared");
            return;
        }
        if (before < 5.f && mReleaseTime >= 5.f)
        {
            const auto focus = home + Vector3(0, 1.65f, 0);
            camera->RetargetTemporaryView(mIslandView, focus + Vector3(2, .4f, -4), focus, .9f);
        }
        return;
    }
    if (phase == "IslandAltarMercySheathe")
    {
        mSheatheTime = std::min(kSheathed, mSheatheTime + dt);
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
