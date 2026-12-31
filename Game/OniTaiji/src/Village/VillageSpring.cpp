#include "VillageScene.h"
#include "ToyLib.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
void VillageScene::UpdateSpring(float dt)
{
    const auto cast = [this](const char* id)
    {
        return dynamic_cast<toy::kit::Character*>(PlacedPrefab(id).Resolve());
    };
    auto* dog = cast(kDog);
    auto* bird = cast("FlyingHisui");
    auto* monkey = cast("RunningSarukichi");
    auto* master = cast("ReturningMaster");
    auto* grandfather = cast("Grandfather");
    auto* grandmother = cast("Grandmother");
    const auto* porch = FindMarker("PorchCenter");
    if (!dog || !bird || !monkey || !master || !grandfather || !grandmother || !porch)
    {
        RequestChange("Title");
        return;
    }
    const auto bench = porch->position + Vector3(0, 0, .43f);
    const auto yard = Vector3(-3, 0, 1);
    const auto& phase = Phases().Current();
    const bool spring = phase == "VillageReturnFinalSpring";
    if (mFinalPhase != phase)
    {
        mFinalTime = spring ? 0.f : 36.f;
        if (!spring)
        {
            SetCurtain(0.f, Vector3::Zero);
        }
        mFinalPhase = phase;
    }
    if (!mSpring.mChild.Resolve())
    {
        ClearCreditSet();
        if (mCredits.mRole)
        {
            mCredits.mRole->SetVisible(false);
            mCredits.mName->SetVisible(false);
        }
        for (const auto* id : {"CarriedPeach", "SwaddledBaby", "LittleHorns", "SupperPetal"})
        {
            PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        }
        for (auto* body : {mPlayer, dog, bird, monkey, master, grandfather, grandmother})
        {
            body->SetVisible(true);
            body->SetCollisionEnabled(false);
            if (auto* gravity = body->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
        }
        mPlayer->SetPosition(yard);
        toy::kit::FaceTowardPointXZ(*mPlayer, yard + Vector3(0, 0, 1));
        const auto prop = [&](const char* name, Vector3 pos, float scale = 1.f)
        {
            auto* actor = AddScenery(std::string("Objects/") + name, pos, scale);
            return actor ? actor->GetHandle() : toy::ActorHandle{};
        };
        mSpring.mChild = prop("OniChild", yard);
        for (auto& foot : mSpring.mFeet)
        {
            foot = prop("ChildFoot", yard);
        }
        mSpring.mTray = prop("DangoTray", bench);
        for (int i = 0; i < 2; ++i)
        {
            auto* elder = i == 0 ? master : grandfather;
            const auto seat = bench + Vector3(i == 0 ? -1.25f : 1.25f, 0, 0);
            elder->SetPosition(seat);
            toy::kit::FaceTowardPointXZ(*elder, seat + Vector3(0, 0, 1));
            mSpring.mCups[i] = prop("TeaCup", seat + Vector3(-.58f, .9f, .65f));
        }
        for (auto& petal : mSpring.mPetals)
        {
            petal = prop("SupperPetal", yard, .55f);
        }
        prop("PeachTree", Vector3(3, 0, -2), 1.25f);
        prop("PeachTree", Vector3(-11, 0, 9), 1.13f);
        prop("PeachTree", Vector3(-15, 0, -3));
        dog->PlayAnimation(spring ? mRun.mRunClip : mRun.mIdleClip);
        bird->PlayAnimation(mSecondWave.mGlideClip);
        monkey->PlayAnimation(mThirdWave.mMonkeyIdle);
        auto* grannySkin = grandmother->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        if (auto* motion = grannySkin ? grannySkin->Animation() : nullptr)
        {
            const int basket = motion->Find("CarryBasket");
            if (basket >= 0)
            {
                grandmother->PlayAnimation(basket);
            }
        }
    }
    const float before = mFinalTime;
    mFinalTime += dt;
    const float t = mFinalTime;
    if (spring && before < 36.f && t >= 36.f)
    {
        EmitSignal("OniTaiji.TellEnding");
    }
    const auto shot = [&](Vector3 eye, Vector3 focus, float duration = 0.f)
    {
        GetApp()->GetCameraManager()->RetargetTemporaryView(mDeparture.mView, eye, focus, duration);
    };
    SetCurtain(1.f - std::min(t / 1.45f, 1.f), Vector3::Zero);
    if (auto* panel = Hud().Panel("PlayerStatus"))
    {
        panel->SetVisible(false);
    }
    HoldSheathedPose();
    auto* child = mSpring.mChild.Resolve();
    auto* tray = mSpring.mTray.Resolve();
    if (!child || !tray)
    {
        RequestChange("Title");
        return;
    }
    const float run = std::clamp((t - 1.2f) / 4.6f, 0.f, 1.f);
    const float stride = 14.f * Math::Pi * run;
    const float hop = std::sin(Math::Pi * std::clamp((t - 11.5f) / .68f, 0.f, 1.f));
    const auto hip = yard + Vector3(0, .59f + .09f * std::abs(std::sin(stride)) + .32f * hop, 11.f - 8.6f * run);
    child->SetPosition(hip + Vector3(0, .018f * std::sin(t * 4), 0));
    child->SetRotation(Quaternion(Vector3::UnitZ, .065f * std::sin(stride) + .14f * hop));
    for (int i = 0; i < 2; ++i)
    {
        if (auto* leg = mSpring.mFeet[i].Resolve())
        {
            const float side = i == 0 ? 1.f : -1.f;
            leg->SetPosition(hip + Vector3(.139f * side, 0, 0));
            leg->SetRotation(Quaternion(Vector3::UnitX, side * .69f * std::sin(stride)));
        }
    }
    const float rush = std::clamp((t - 14.4f) / 4.f, 0.f, 1.f);
    dog->SetPosition(yard + Vector3(10.f - 8.f * rush, 0, 1.4f));
    toy::kit::FaceTowardPointXZ(*dog, hip);
    if (before < 18.4f && t >= 18.4f)
    {
        dog->PlayAnimation(mRun.mIdleClip);
    }
    const float angle = .43f * (t - 19.f);
    bird->SetPosition(Vector3(8.f * std::sin(angle), 9.45f + .35f * std::sin(t * 2), 7.f * std::cos(angle)));
    toy::kit::FaceTowardPointXZ(*bird, bird->GetPosition() + Vector3(std::cos(angle), 0, -std::sin(angle)));
    monkey->SetPosition(Vector3(2.1f, 8.86f, -.6f));
    toy::kit::FaceTowardPointXZ(*monkey, yard);
    for (int i = 0; i < 2; ++i)
    {
        auto* elder = i == 0 ? master : grandfather;
        auto* skin = elder->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
        auto* motion = skin ? skin->Animation() : nullptr;
        const int tea = motion ? motion->Find("PorchTea") : -1;
        if (tea >= 0 && motion->CurrentClip() != tea)
        {
            motion->Play(tea);
        }
    }
    const float approach = std::clamp((t - 22.f) / 5.f, 0.f, 1.f);
    const auto granny = Vector3(-6.f, 0, -3.f + approach * 5.f);
    grandmother->SetPosition(granny);
    toy::kit::FaceTowardPointXZ(*grandmother, granny + Vector3(.5f, 0, 1));
    tray->SetPosition(granny + Vector3(.29f, 1.41f, .72f));
    float seed{};
    for (auto handle : mSpring.mPetals)
    {
        if (auto* petal = handle.Resolve())
        {
            petal->SetPosition(yard + Vector3(6.f * std::sin(seed * 3) + .6f * std::sin(t + seed),
                                              8.f - std::fmod(seed * 2.f + t * .82f, 8.f),
                                              5.f * std::cos(seed) + .5f * std::cos(t + seed)));
            petal->SetRotation(Quaternion(Vector3::UnitZ, seed + t * 2));
        }
        seed += 2.39f;
    }
    if (t < 5.8f)
    {
        shot(hip + Vector3(2.5f, 1.1f, -4), hip + Vector3(0, .43f, 0));
    }
    else if (t < 15.f)
    {
        shot(yard + Vector3(4.7f, 2.2f, 2.4f), yard + Vector3(0, 1.5f, 1.3f));
    }
    else if (t < 18.5f)
    {
        shot(yard + Vector3(-2.8f, 2.8f, 6.4f), dog->GetPosition() + Vector3(0, 1, 0));
    }
    else if (t < 21.5f)
    {
        shot(Vector3(5, 9.6f, 14), Vector3(1, 9.05f, 2.f));
    }
    else if (t < 24.5f)
    {
        shot(bench + Vector3(0, 1.55f, 5.5f), bench + Vector3(0, 1.22f, 0));
    }
    else if (t < 28.f)
    {
        shot(granny + Vector3(2.1f, 2.35f, 4), granny + Vector3(0, 1.65f, 0));
    }
    else
    {
        const float rise = std::min(1.f, (t - 28.f) / 8.f);
        shot(Vector3(-2, 4 + 17 * rise, 10 + 12 * rise), Vector3(-3, 1, 0));
    }
}
} // namespace onitaiji
