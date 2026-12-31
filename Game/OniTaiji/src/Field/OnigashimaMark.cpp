#include "OnigashimaScene.h"
#include "../Audio/EventSound.h"
#include "Animation/AnimationPlayer.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
namespace
{
const Vector3 kPalmOffset(0, .04f, -.2f);

// 会話中はシーンの時間が止まっても、DialogueShot が向きと骨格を更新する。
// 会話と主人公の Actor の後で、印の位置だけを最終姿勢に合わせる。
class HandMarkFollower final : public toy::Actor
{
public:
    HandMarkFollower(toy::Application* app, toy::ActorHandle hero, toy::ActorHandle mark)
        : Actor(app), mHero(hero), mMark(mark)
    {
        SetUpdateWhilePaused(true);
    }

    void OnUpdate(float) override
    {
        auto* mark = mMark.Resolve();
        auto* hero = mHero.Resolve();
        if (!mark || !hero || !mark->GetComponent<toy::MeshComponent>()->IsVisible())
        {
            DestroyActor();
            return;
        }
        auto* skin = hero->GetComponent<toy::SkeletalMeshComponent>();
        Matrix4 joint;
        if (skin && skin->BoneWorld("hand_L", joint))
        {
            mark->SetPosition(Vector3::Transform(Vector3::Zero, joint) + kPalmOffset);
        }
    }

private:
    toy::ActorHandle mHero{};
    toy::ActorHandle mMark{};
};
}

void OnigashimaScene::UpdateHandMark(float dt)
{
    const auto& phase = Phases().Current();
    const bool surge = phase == "IslandAltarCoreMark";
    const bool offer = phase == "IslandAltarCoreOffer";
    auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("AltarMaster").Resolve());
    auto* body = mPlayer->GetActorHandle().Resolve();
    auto* skin = body ? body->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
    if (!master || !skin)
    {
        RequestChange("Title");
        return;
    }

    auto* camera = GetApp()->GetCameraManager();
    auto* mark = PlacedActor("HandMark").Resolve();
    const auto hero = mPlayer->GetPosition();
    const auto& beside = mMasterBeside;
    Matrix4 joint;
    const auto hand = skin->BoneWorld("hand_L", joint) ? Vector3::Transform(Vector3::Zero, joint) :
        hero + Vector3(.55f, 1.45f, -.35f);
    const auto palm = hand + kPalmOffset;
    if (mMarkTime == 0.f)
    {
        mMasterStart = master->GetPosition();
        mMasterBeside = mCalamityLanding + Vector3(1.65f, 0, 8.6f);
        SnapToTop(mMasterBeside);
        mark->SetRotation(Quaternion(Vector3::UnitX, -Math::Pi * .5f));
        auto* mesh = mark->GetComponent<toy::MeshComponent>();
        if (!mesh->IsVisible())
        {
            mesh->SetVisible(true);
            CreateActor<HandMarkFollower>(body->GetHandle(), mark->GetHandle());
        }
        if (surge)
        {
            sound::kBlackMark.Play(GetApp());
            mIslandView = camera->BeginTemporaryView(palm + Vector3(.6f, .5f, -2.5f), palm, .55f);
        }
        else
        {
            // F9 で師匠が駆け寄った後から開始する場合。
            mMarkTime = 6.f;
            master->SetPosition(beside);
            toy::kit::FaceTowardPointXZ(*master, hero);
            toy::kit::FaceTowardPointXZ(*mPlayer, beside);
        }
    }
    const float before = mMarkTime;
    mMarkTime += dt;
    const float spread = std::clamp(mMarkTime / 1.8f, 0.f, 1.f);
    mark->SetPosition(palm);
    const float remaining = 1.f - std::clamp((mReleaseTime - 3.f), 0.f, 1.f);
    mark->SetScale(remaining * (.055f + spread * .14f) * (1.f + .12f * std::sin(mMarkTime * 11.f)));
    if (surge)
    {
        if (before < 1.8f && mMarkTime >= 1.8f)
        {
            sound::kDarkMist.Play(GetApp());
            PlayParticle("ShadowBurst", hand, .45f);
            PlayParticle("ShadowWave", hero);
            const int hit = mPlayer->MotionPlayer()->Find("Armature_RPG|hit1");
            if (hit >= 0)
            {
                mPlayer->PlayAnimationOnce(hit);
            }
            camera->RetargetTemporaryView(mIslandView, hero + Vector3(6, 4, -8),
                                          hero + Vector3(1, 1.6f, -1), .7f);
        }
        if (before < 2.15f && mMarkTime >= 2.15f && skin->BoneWorld("arm_lo_L", joint))
        {
            PlayParticle("ShadowBurst", Vector3::Transform(Vector3::Zero, joint), .32f);
        }
        if (before < 2.3f && mMarkTime >= 2.3f)
        {
            master->CrossFadeAnimation(mMasterRun, .12f);
            toy::kit::FaceTowardPointXZ(*master, beside);
        }
        if (mMarkTime >= 2.3f && before < 5.5f)
        {
            const float run = std::min(1.f, (mMarkTime - 2.3f) / 3.2f);
            master->SetPosition(Vector3::Lerp(mMasterStart, beside, run));
            if (mMarkTime >= 5.5f)
            {
                master->CrossFadeAnimation(mMasterIdle, .15f);
                toy::kit::FaceTowardPointXZ(*master, hero);
                toy::kit::FaceTowardPointXZ(*mPlayer, beside);
            }
        }
    }
    if (offer)
    {
        const float previous = mOfferTime;
        if (previous == 0.f)
        {
            master->PlayAnimationOnce(mInspectArm, mMasterIdle);
            sound::kBlackMark.Play(GetApp());
            const auto focus = Vector3::Lerp(hero, beside, .5f) + Vector3(0, 1.75f, 0);
            mIslandView = camera->BeginTemporaryView(focus + Vector3(-3, 1, -4), focus, .5f);
        }
        mOfferTime += dt;
        // 影が師匠の胸に届く寸前で、桃太郎が引き戻す。
        const auto chest = beside + Vector3(0, 1.9f, 0);
        for (int i = 1; i <= 10; ++i)
        {
            const float beat = i * .25f;
            if (previous < beat && mOfferTime >= beat)
            {
                const float reach = std::min(beat / 2.f, (2.5f - beat) / .5f);
                PlayParticle("ShadowBurst", Vector3::Lerp(hand, chest, reach * .85f), .22f);
            }
        }
        if (previous < 2.5f && mOfferTime >= 2.5f)
        {
            sound::kGlow.Play(GetApp());
            PlayParticle("PeachLife", hand, .65f);
        }
    }
    if ((surge || offer) && mIslandView)
    {
        camera->UpdateTemporaryView(mIslandView, dt);
    }
}
} // namespace onitaiji
