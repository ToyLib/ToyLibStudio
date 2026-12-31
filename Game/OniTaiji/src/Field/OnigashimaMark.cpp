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
    if (!mMarkReady)
    {
        mMarkReady = true;
        mMasterBeside = mCalamityLanding + Vector3(1.65f, 0, 8.6f);
        SnapToTop(mMasterBeside);
        mark->SetRotation(Quaternion(Vector3::UnitX, -Math::Pi * .5f));
        auto* mesh = mark->GetComponent<toy::MeshComponent>();
        if (!mesh->IsVisible())
        {
            mesh->SetVisible(true);
            CreateActor<HandMarkFollower>(body->GetHandle(), mark->GetHandle());
        }
        if (!surge)
        {
            // F9 で師匠が駆け寄った後から開始する場合。
            mMarkPulse = 66.f;
            master->SetPosition(beside);
            toy::kit::FaceTowardPointXZ(*master, hero);
            toy::kit::FaceTowardPointXZ(*mPlayer, beside);
        }
    }
    mark->SetPosition(palm);
    const auto currentHand = [skin, hand]()
    {
        Matrix4 wrist;
        return skin->BoneWorld("hand_L", wrist) ? Vector3::Transform(Vector3::Zero, wrist) : hand;
    };
    if (surge && mIslandCut.BeginPhase(Phases().Current()))
    {
        const auto& cut = mDirection.cuts.at("CoreMark");
        const auto& close = cut.shots.at(0);
        const auto& wide = cut.shots.at(1);
        const float arm = cut.cues.at("Arm");
        const float run = cut.cues.at("Run");
        const float stop = cut.cues.at("Stop");
        sound::kBlackMark.Play(GetApp());
        toy::kit::cutscene::StageShot(mIslandCut, close, palm);
        mIslandCut.Wait(close.duration).Do([this, hero, currentHand]()
        {
            sound::kDarkMist.Play(GetApp());
            PlayParticle("ShadowBurst", currentHand(), .45f);
            PlayParticle("ShadowWave", hero);
            const int hit = mPlayer->MotionPlayer()->Find("Armature_RPG|hit1");
            if (hit >= 0)
            {
                mPlayer->PlayAnimationOnce(hit);
            }
        });
        toy::kit::cutscene::StageShot(mIslandCut, wide, hero);
        mIslandCut.Wait(arm - close.duration).Do([this, skin]()
        {
            Matrix4 elbow;
            if (skin->BoneWorld("arm_lo_L", elbow))
            {
                PlayParticle("ShadowBurst", Vector3::Transform(Vector3::Zero, elbow), .32f);
            }
        }).Wait(run - arm).Do([this, master, beside]()
        {
            master->CrossFadeAnimation(mMasterRun, .12f);
            toy::kit::FaceTowardPointXZ(*master, beside);
        }).Tween(stop - run, [master, start = master->GetPosition(), beside](float t)
        {
            master->SetPosition(Vector3::Lerp(start, beside, t));
        }).Do([this, master, hero, beside]()
        {
            master->CrossFadeAnimation(mMasterIdle, .15f);
            toy::kit::FaceTowardPointXZ(*master, hero);
            toy::kit::FaceTowardPointXZ(*mPlayer, beside);
        }).Wait(cut.Duration() - stop);
    }
    if (offer && mIslandCut.BeginPhase(Phases().Current()))
    {
        const auto& cut = mDirection.cuts.at("CoreOffer");
        master->PlayAnimationOnce(mInspectArm, mMasterIdle);
        sound::kBlackMark.Play(GetApp());
        toy::kit::cutscene::StageShot(mIslandCut, cut.shots.front(), Vector3::Lerp(hero, beside, .5f) + Vector3(0, 1.75f, 0));
        // 影が師匠の胸に届く寸前で、桃太郎が引き戻す。
        const auto chest = beside + Vector3(0, 1.9f, 0);
        const float pull = cut.cues.at("Pull");
        for (int i = 1; i <= 10; ++i)
        {
            const float reach = std::min(i / 8.f, (10 - i) / 2.f);
            mIslandCut.Wait(pull / 10.f).Do([this, currentHand, chest, reach]()
            {
                PlayParticle("ShadowBurst", Vector3::Lerp(currentHand(), chest, reach * .85f), .22f);
            });
        }
        mIslandCut.Do([this, currentHand]()
        {
            sound::kGlow.Play(GetApp());
            PlayParticle("PeachLife", currentHand(), .65f);
        }).Wait(cut.Duration() - pull);
    }
    if (surge || offer)
    {
        mIslandCut.Update(dt, *camera, mIslandView);
    }
    mMarkPulse += dt * 11.f;
    const float spread = surge ? std::min(1.f, mIslandCut.Elapsed() / mDirection.cuts.at("CoreMark").shots.front().duration) : 1.f;
    const float remaining = phase == "IslandAltarMercyRelease" && mIslandCut.Phase() == phase ?
        std::clamp(mDirection.cuts.at("MercyRelease").cues.at("Clear") - mIslandCut.Elapsed(), 0.f, 1.f) : 1.f;
    mark->SetScale(remaining * (.055f + spread * .14f) * (1.f + .12f * std::sin(mMarkPulse)));
}
} // namespace onitaiji
