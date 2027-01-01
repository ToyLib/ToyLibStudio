#include "VillageScene.h"
#include "ToyLib.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>
#include <limits>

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
    if (!mSpring.mChild.Resolve())
    {
        ClearCreditSet();
        if (mCredits.mRole)
        {
            mCredits.mRole->SetVisible(false);
            mCredits.mName->SetVisible(false);
        }
        for (const auto* id : {"CarriedPeach", "SwaddledBaby", "LittleHorns", SupperPetalId().c_str()})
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
    const auto& cut = mDirection.cuts.at("FinalSpring");
    if (mReturnCut.BeginPhase(Phases().Current()))
    {
        if (cut.shots.size() != 7)
        {
            throw std::runtime_error("FinalSpring requires seven shots");
        }
        if (spring)
        {
            toy::kit::cutscene::Cutscene camera, action;
            for (std::size_t i = 0; i < cut.shots.size(); ++i)
            {
                camera.Tween(cut.shots[i].duration, [this, i](float progress)
                {
                    mSpring.mShot = i;
                    mSpring.mProgress = progress;
                });
            }
            action.Wait(cut.cues.at("Rest")).Do([this, dog]() { dog->PlayAnimation(mRun.mIdleClip); });
            mReturnCut.Parallel({camera, action});
        }
        else
        {
            // 語りと幕の切り替えは KitScenario/Phase に任せ、最後の構図と花びらを維持する。
            mSpring.mShot = cut.shots.size() - 1;
            mSpring.mProgress = 1.f;
            mReturnCut.Wait(std::numeric_limits<float>::max());
        }
    }
    auto* camera = GetApp()->GetCameraManager();
    if (mReturnCut.Update(dt, *camera, mDeparture.mView) && spring)
    {
        EmitSignal("OniTaiji.TellEnding");
    }
    const float t = mReturnCut.Elapsed() + (spring ? 0.f : cut.Duration());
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
    // 動く被写体はそのフレームの位置を原点とする。
    const auto& shot = cut.shots[mSpring.mShot];
    Vector3 eye(shot.eye[0], shot.eye[1], shot.eye[2]);
    Vector3 target(shot.target[0], shot.target[1], shot.target[2]);
    switch (mSpring.mShot)
    {
    case 0:
        eye += hip;
        target += hip;
        break;
    case 1:
        eye += yard;
        target += yard;
        break;
    case 2:
        eye += yard;
        target += dog->GetPosition();
        break;
    case 4:
        eye += bench;
        target += bench;
        break;
    case 5:
        eye += granny;
        target += granny;
        break;
    case 6:
        eye += Vector3(0, 17, 12) * mSpring.mProgress;
        break;
    default:
        break;
    }
    camera->FollowTemporaryView(mDeparture.mView, eye, target);
}
} // namespace onitaiji
