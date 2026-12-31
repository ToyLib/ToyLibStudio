#include "VillageScene.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
std::string VillageScene::SupperLine() const
{
    if (mSupperTime < 1.f)
    {
        return {};
    }
    if (mSupperTime < 4.5f)
    {
        return "犬丸「婆さま、そこは誰の席？」";
    }
    if (mSupperTime < 8.f)
    {
        return "お婆さん「羅刹丸のさ。ほら、いつもの大きなお椀だよ」";
    }
    if (mSupperTime < 11.5f)
    {
        return "師匠「……おぬしの分、よそっておいたぞ」";
    }
    if (mSupperTime < 15.f)
    {
        return "桃太郎「それじゃあ、みんなで……いただきます！」";
    }
    if (mSupperTime < 20.5f)
    {
        return {};
    }
    if (mSupperTime < 22.f)
    {
        return "お婆さん「……おや。」";
    }
    if (mSupperTime < 24.f)
    {
        return "お爺さん「どうしたんじゃ？」";
    }
    return mSupperTime < 26.5f ? "お婆さん「ふふっ。なんでもないよ。」" : "";
}

void VillageScene::HideStatus()
{
    for (const auto* id : {"PlayerHP", "PlayerMP", "MagicCooldown", "InumaruHP", "HisuiHP", "SarukichiHP"})
    {
        Hud().ShowGaugeWhen(id, [] { return false; });
    }
    if (auto* panel = Hud().Panel("PlayerStatus"))
    {
        panel->SetAlpha(0.f);
    }
}

void VillageScene::HoldSheathedPose()
{
    auto* skin = mPlayer->GetActorHandle().Resolve()->GetComponent<toy::SkeletalMeshComponent>();
    if (auto* motion = skin ? skin->Animation() : nullptr)
    {
        const int clip = motion->Find("Armature_RPG|sheathe");
        if (clip >= 0)
        {
            if (motion->CurrentClip() != clip)
            {
                motion->Play(clip);
            }
            motion->Pause();
            motion->Seek(1.92f);
        }
    }
}

void VillageScene::UpdateSupper(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    auto* table = PlacedActor("SupperTable").Resolve();
    const auto center = table->GetPosition();
    const auto bowl = PlacedActor("RasetsumaruBowl").Resolve()->GetPosition();
    auto* petal = PlacedActor("SupperPetal").Resolve();
    const auto focus = center + Vector3(0, .45f, 0);
    const auto wide = center + Vector3(0, 6.4f, 10.f);
    if (!mSupperStarted)
    {
        mSupperStarted = true;
        mPetalRest = petal->GetPosition();
        if (mDeparture.mView)
        {
            camera->CancelTemporaryView(mDeparture.mView);
        }
        for (const auto* id : {"SupperTable", "RiceBowl", "RasetsumaruBowl"})
        {
            PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(true);
        }
        auto* light = table->CreateComponent<toy::PointLightComponent>();
        light->SetLocalOffset(Vector3(0, 3.5f, 0));
        light->SetColor(Vector3(1.f, .66f, .32f));
        light->SetRadius(5.3f);
        light->SetIntensity(.7f);
        mDeparture.mView = camera->BeginTemporaryView(wide, focus, 0.f);
    }

    // F9 直接開始時にも HUD のバインドが終わった最初のフレームで隠す。
    if (mSupperTime == 0.f && dt > 0.f)
    {
        HideStatus();
    }

    // 正面の一席だけを空け、仲間の追従中もそれぞれの椀の前に留める。
    const auto seat = [&](toy::kit::Prefab* guest, float x, float z, float height = 0.f)
    {
        if (!guest)
        {
            return;
        }
        if (mSupperTime == 0.f)
        {
            guest->SetCollisionEnabled(false);
            if (auto* body = dynamic_cast<toy::kit::Character*>(guest); body && body->Gravity())
            {
                body->Gravity()->SetTickEnabled(false);
            }
        }
        guest->SetPosition(center + Vector3(x, height - 1.05f, z));
        toy::kit::FaceTowardPointXZ(*guest, center);
    };
    seat(PlacedPrefab("ReturningMaster").Resolve(), -2.4f, 2.4f);
    seat(PlacedPrefab("Grandfather").Resolve(), -3.4f, 0);
    seat(PlacedPrefab("Grandmother").Resolve(), -2.4f, -2.4f);
    seat(mPlayer, 0, -3.4f);
    seat(PlacedPrefab("VillageGuard").Resolve(), 2.4f, -2.4f);
    seat(PlacedPrefab("VillageHisui").Resolve(), 3.4f, 0, .8f);
    seat(PlacedPrefab("VillageSarukichi").Resolve(), 2.4f, 2.4f);

    // 食卓では刀を抜かず、鬼ヶ島で納刀した姿を保つ。
    HoldSheathedPose();

    const float before = mSupperTime;
    mSupperTime = std::min(32.f, mSupperTime + dt);
    if (before < 3.6f && mSupperTime >= 3.6f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, bowl + Vector3(.65f, 1.45f, 2.45f),
                                      bowl + Vector3(0, .34f, 0), 1.25f);
    }
    if (before < 7.5f && mSupperTime >= 7.5f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, bowl + Vector3(1.7f, 1.55f, -1.1f),
                                      bowl + Vector3(-1.65f, .86f, .3f), 1.f);
    }
    if (before < 11.f && mSupperTime >= 11.f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, wide, focus, 1.8f);
    }
    if (before < 15.f && mSupperTime >= 15.f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, bowl + Vector3(.45f, 2.3f, 4.2f),
                                      bowl + Vector3(-.2f, 1.2f, 0), 1.7f);
    }
    constexpr float kFall = 16.f;
    constexpr float kLand = 20.f;
    if (mSupperTime >= kFall && before < kLand)
    {
        // 一枚だけが風に揺れながら落ち、卓面に近づくにつれて傾きと振幅が収まる。
        const float t = std::clamp((mSupperTime - kFall) / (kLand - kFall), 0.f, 1.f);
        const float drift = 1.f - t;
        const float sway = t * Math::Pi * 4.5f;
        petal->GetComponent<toy::MeshComponent>()->SetVisible(true);
        petal->SetPosition(mPetalRest + Vector3(
            drift * (.7f + 1.1f * std::sin(sway)),
            3.1f * drift + .08f * std::sin(2.f * sway) * drift,
            drift * (.28f * std::cos(sway) + .12f)));
        const Quaternion turn(Vector3::UnitY, .6f + 7.f * t);
        const Quaternion roll(Vector3::UnitX, drift * (1.f + 1.6f * std::sin(sway)));
        petal->SetRotation(Quaternion::Concatenate(roll, turn));
    }
    if (before < 17.3f && mSupperTime >= 17.3f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, bowl + Vector3(.32f, 1.35f, 2.25f),
                                      bowl + Vector3(-.24f, .33f, 0), 2.7f);
    }
    if (before < 20.5f && mSupperTime >= 20.5f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, center + Vector3(-.3f, 2.2f, 1.2f),
                                      center + Vector3(-2.65f, .92f, -1.35f), .85f);
    }
    if (before < 25.5f && mSupperTime >= 25.5f)
    {
        camera->RetargetTemporaryView(mDeparture.mView, bowl + Vector3(.45f, 1.45f, 2.95f),
                                      bowl + Vector3(-.1f, .79f, 0), 1.35f);
    }
    if (before < 27.f && mSupperTime >= 27.f)
    {
        if (auto* steam = PlayParticle("BowlSteam", bowl + Vector3(0, .59f, 0)))
        {
            mSteam = steam->GetHandle();
        }
    }
    if (before < 32.f && mSupperTime >= 32.f && Phases().Current() == "VillageReturnSupper")
    {
        EmitSignal("OniTaiji.SupperOver");
    }
    camera->UpdateTemporaryView(mDeparture.mView, dt);
}
} // namespace onitaiji
