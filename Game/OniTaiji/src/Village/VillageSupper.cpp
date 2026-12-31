#include "VillageScene.h"
#include "Animation/AnimationPlayer.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "KitCutscene/ShotSequence.h"
#include <cmath>

namespace onitaiji
{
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

void VillageScene::BeginSupper()
{
    using toy::kit::cutscene::Cutscene;
    auto cut = mDirection.cuts.at("Supper");
    const auto& track = cut.parallel.at("Petal");
    const float fall = cut.cues.at(track.begin);
    const float land = cut.cues.at(track.end);
    cut.cues.erase(track.begin);
    cut.cues.erase(track.end);
    auto* table = PlacedActor(cut.origin).Resolve();
    const auto center = table->GetPosition();
    const auto bowl = PlacedActor("RasetsumaruBowl").Resolve()->GetPosition();
    const auto world = [center](const std::array<float, 3>& point)
    {
        return center + Vector3(point[0], point[1], point[2]);
    };
    const auto line = [this](const char* text)
    {
        return [this, text]() { mSupperLine = text; };
    };
    const std::map<std::string, Cutscene::Action> actions{
        {"Seat", line("犬丸「婆さま、そこは誰の席？」")},
        {"Bowl", line("お婆さん「羅刹丸のさ。ほら、いつもの大きなお椀だよ」")},
        {"Master", line("師匠「……おぬしの分、よそっておいたぞ」")},
        {"Meal", line("桃太郎「それじゃあ、みんなで……いただきます！」")},
        {"Silence", line("")},
        {"Notice", line("お婆さん「……おや。」")},
        {"Question", line("お爺さん「どうしたんじゃ？」")},
        {"Smile", line("お婆さん「ふふっ。なんでもないよ。」")},
        {"Quiet", line("")},
        {"Steam", [this, bowl]()
        {
            if (auto* steam = PlayParticle("BowlSteam", bowl + Vector3(0, .59f, 0)))
            {
                mSteam = steam->GetHandle();
            }
        }}
    };
    if (land <= fall || cut.cues.size() != actions.size())
    {
        throw std::runtime_error("Invalid Supper cues");
    }
    Cutscene shots, petals;
    toy::kit::cutscene::AppendShots(shots, cut, world, actions);
    auto* petal = PlacedActor(track.target).Resolve();
    petals.Wait(fall).Tween(land - fall, [petal, rest = petal->GetPosition()](float t)
    {
        // 一枚だけが風に揺れながら落ち、卓面に近づくにつれて傾きと振幅が収まる。
        const float drift = 1.f - t;
        const float sway = t * Math::Pi * 4.5f;
        petal->GetComponent<toy::MeshComponent>()->SetVisible(true);
        petal->SetPosition(rest + Vector3(
            drift * (.7f + 1.1f * std::sin(sway)),
            3.1f * drift + .08f * std::sin(2.f * sway) * drift,
            drift * (.28f * std::cos(sway) + .12f)));
        const Quaternion turn(Vector3::UnitY, .6f + 7.f * t);
        const Quaternion roll(Vector3::UnitX, drift * (1.f + 1.6f * std::sin(sway)));
        petal->SetRotation(Quaternion::Concatenate(roll, turn));
    });
    // 暗転中も追従カメラに戻さず、縁側の開始時に一時視点を解放する。
    mSupper.Parallel({shots, petals});

    for (const auto* id : {"SupperTable", "RiceBowl", "RasetsumaruBowl"})
    {
        PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    auto* light = table->CreateComponent<toy::PointLightComponent>();
    light->SetLocalOffset(Vector3(0, 3.5f, 0));
    light->SetColor(Vector3(1.f, .66f, .32f));
    light->SetRadius(5.3f);
    light->SetIntensity(.7f);
}

void VillageScene::UpdateSupper(float dt)
{
    if (!mSupper.Started())
    {
        BeginSupper();
    }
    const auto center = PlacedActor(mDirection.cuts.at("Supper").origin).Resolve()->GetPosition();
    // F9 直接開始時にも HUD のバインドが終わった最初のフレームで隠す。
    if (mSupper.Elapsed() == 0.f && dt > 0.f)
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
        if (mSupper.Elapsed() == 0.f)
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

    if (mSupper.Update(dt, *GetApp()->GetCameraManager(), mDeparture.mView) &&
        Phases().Current() == "VillageReturnSupper")
    {
        EmitSignal("OniTaiji.SupperOver");
    }
}
} // namespace onitaiji
