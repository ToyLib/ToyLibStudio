#include "VillageScene.h"
#include "KitCore/Audio.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{

void VillageScene::PlayIslandRumble()
{
    toy::kit::PlaySE(GetApp(), toy::Mount::Definitions, "SE/Event/IslandRumble.wav", {.volume = .65f});
}

void VillageScene::ShowPillar(float rise)
{
    const auto* island = FindMarker("IslandHorizon");
    if (!island)
    {
        toy::LogError("Village: missing IslandHorizon");
        RequestChange("Title");
        return;
    }
    auto* pillar = mPillar.Resolve();
    if (!pillar)
    {
        pillar = CreateActor<toy::Actor>();
        mPillar = pillar->GetHandle();
        // 山の稜線から黒い芯を立て、左右に紫の光を走らせる。
        auto shaft = [pillar](float x, float radius, float height, Vector3 color)
        {
            auto* ray = pillar->CreateComponent<toy::PrimitiveComponent>();
            ray->SetCylinder(radius, height);
            ray->SetLocalPositon(Vector3(x, height * .5f, 0));
            ray->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
            ray->SetColor(color);
        };
        shaft(0, 2.1f, 58.f, Vector3(.009f, .003f, .018f));
        for (float side : {-1.f, 1.f})
        {
            shaft(side * 2.15f, .19f, 58.f, Vector3(.82f, .36f, 1.f));
            shaft(side * 2.85f, .07f, 42.f + side * 5.f, Vector3(.56f, .08f, .95f));
            shaft(side * 3.6f, .13f, 34.f - side * 4.f, Vector3(.21f, .035f, .36f));
        }
    }
    // 柱全体を地中からせり上げる。会話後も村から見えるよう残す。
    pillar->SetPosition(island->position - Vector3(0, 58.f * (1.f - rise), 0));
}

void VillageScene::UpdateTremor(float dt)
{
    const auto* eye = FindMarker("IslandEye");
    const auto* island = FindMarker("IslandHorizon");
    const auto* approach = FindMarker("ShrineApproach");
    if (!eye || !island || !approach)
    {
        toy::LogError("Village: missing tremor markers");
        RequestChange("Title");
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto previous = mTremorTime;
    mTremorTime += dt;
    const float t = mTremorTime;
    if (!mNightView)
    {
        mNightView = camera->BeginTemporaryView(Vector3(0, 4, 9), approach->position, .55f);
        if (!mNightView)
        {
            RequestChange("Title");
            return;
        }
        PlayIslandRumble();
    }
    // 村道から祠の上へ視点を上げ、二度目の震動で山の向こうを映す。
    const auto smooth = [](float u)
    {
        u = std::clamp(u, 0.f, 1.f);
        return u * u * (3.f - 2.f * u);
    };
    const float pan = smooth((t - .65f) / 2.7f);
    const float rise = smooth((t - 2.7f) / 1.75f);
    const float shake = .095f * (1.f - smooth((t - 1.f) / 1.5f)) +
                        .18f * smooth((t - 2.9f) / .3f) * (1.f - smooth((t - 3.3f) / 2.f));
    const Vector3 offset(std::sin(41.f * t) * shake, std::sin(53.f * t) * shake, 0);
    if (t >= .55f)
    {
        const Vector3 start(0, 4, 9);
        const auto target = island->position + Vector3(0, 8.f + 10.f * rise, 0);
        camera->RetargetTemporaryView(mNightView, start + (eye->position - start) * pan + offset,
                                      approach->position + (target - approach->position) * pan, 0.f);
    }
    if (rise > 0.f)
    {
        ShowPillar(rise);
    }
    if (previous < 4.f && t >= 4.f)
    {
        // 遠景の間に戦闘用の犬丸を退場させ、戦闘不能でも会話の演者に交代できるようにする。
        if (auto* guard = PlacedPrefab("VillageGuard").Resolve())
        {
            guard->Despawn();
        }
        mPlayer->SetPosition(approach->position);
        toy::kit::FaceTowardPointXZ(*mPlayer, island->position);
    }
    camera->UpdateTemporaryView(mNightView, dt);
    if (t >= 6.6f)
    {
        camera->CancelTemporaryView(mNightView);
        mNightView = 0;
        EmitSignal("OniTaiji.PillarSeen");
    }
}

} // namespace onitaiji
