#include "VillageScene.h"
#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include <algorithm>
#include <utility>

namespace onitaiji
{

void VillageScene::JoinBattle()
{
    if (!mJoinBattle)
    {
        toy::LogError("Village: missing Inumaru companion placement");
        RequestChange("Title");
        return;
    }
    mRetryPhase = "PromiseKept";
    auto join = std::exchange(mJoinBattle, {});
    join();
}

void VillageScene::SetLanterns(int darkRows)
{
    if (darkRows == mDarkRows)
    {
        return;
    }
    mDarkRows = darkRows;
    // 左右三基ずつ。火袋を覆う薄い箱と点光源を同時に切り替える。
    for (int i = 0; i < 6; ++i)
    {
        auto* lantern = PlacedActor("StoneLantern" + std::to_string(i + 1)).Resolve();
        if (!lantern)
        {
            toy::LogError("Village: missing stone lantern %d", i + 1);
            RequestChange("Title");
            return;
        }
        auto* lamp = lantern->GetComponent<toy::PrimitiveComponent>();
        auto* light = lantern->GetComponent<toy::PointLightComponent>();
        if (!lamp)
        {
            lamp = lantern->CreateComponent<toy::PrimitiveComponent>();
            lamp->SetBox(Vector3(.72f, .57f, .72f));
            lamp->SetLocalPositon(Vector3(0, 2, 0));
            lamp->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
        }
        if (!light)
        {
            light = lantern->CreateComponent<toy::PointLightComponent>();
            light->SetLocalOffset(Vector3(0, 2, 0));
            light->SetColor(Vector3(1.f, .48f, .12f));
            light->SetRadius(5.f);
            light->SetIntensity(2.2f);
        }
        const bool lit = i % 3 >= darkRows;
        lamp->SetColor(lit ? Vector3(1.f, .65f, .23f) : Vector3(.035f, .028f, .05f));
        light->SetEnabled(lit);
    }
}

bool VillageScene::StartMist()
{
    const auto* source = FindMarker("MistSource");
    auto* mist = source ? PlayParticle("ShadowMist", source->position) : nullptr;
    if (!mist)
    {
        toy::LogError("Village: missing shadow battle setup");
        RequestChange("Title");
        return false;
    }
    mMist = mist->GetHandle();
    if (auto* shrine = PlacedActor("PeachShrine").Resolve())
    {
        if (auto* light = shrine->GetComponent<toy::PointLightComponent>())
        {
            light->SetEnabled(false);
        }
    }
    return true;
}

void VillageScene::UpdateMist(float dt)
{
    const float previous = mMistTime;
    mMistTime += dt;
    if (mMistTime < 3.f)
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mNightView)
    {
        const auto* eye = FindMarker("MistEye");
        const auto* source = FindMarker("MistSource");
        const auto* dog = PlacedPrefab(kDog).Resolve();
        if (!eye || !dog || !mJoinBattle || !source || !StartMist())
        {
            RequestChange("Title");
            return;
        }
        mGuardPosition = dog->GetPosition();
        mNightView = camera->BeginTemporaryView(eye->position, source->position, .65f);
        if (!mNightView)
        {
            RequestChange("Title");
            return;
        }
    }
    // 祠から村の入口へ引きながら、霧に追いつかれた列から消灯する。
    // 戦闘中も残る薄い霧とは別に、消灯の間だけ道を走る濃い霧を放つ。
    constexpr float kWaveStart{4.5f};
    if (previous < kWaveStart && mMistTime >= kWaveStart)
    {
        const auto* source = FindMarker("MistSource");
        if (!source || !PlayParticle("ShadowWave", source->position))
        {
            toy::LogError("Village: missing ShadowWave");
            RequestChange("Title");
            return;
        }
    }
    const float travel = std::clamp((mMistTime - kWaveStart) / 4.f, 0.f, 1.f);
    if (travel > 0.f)
    {
        const float z = -5.f + 29.f * travel;
        camera->RetargetTemporaryView(mNightView, Vector3(0, 6.5f + 3.f * travel, z),
                                      Vector3(0, 1, z - 12.f), 0.f);
    }
    SetLanterns(mMistTime < kWaveStart ? 0 : travel < .4f ? 1 : travel < .96f ? 2 : 3);
    camera->UpdateTemporaryView(mNightView, dt);
    if (mMistTime >= 9.f)
    {
        camera->CancelTemporaryView(mNightView);
        mNightView = 0;
        EmitSignal("OniTaiji.LanternsOut");
    }
}

} // namespace onitaiji
