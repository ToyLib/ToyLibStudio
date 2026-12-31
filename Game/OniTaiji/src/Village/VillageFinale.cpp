#include "VillageScene.h"
#include "../Audio/EventSound.h"
#include "Camera/CameraManager.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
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
}

std::string VillageScene::FinaleLine() const
{
    if (mFinalPhase == "VillageReturnFinalHorns")
    {
        if (mFinalTime < 1.8f)
        {
            return {};
        }
        if (mFinalTime < 4.5f)
        {
            return "お爺さん「……鬼の子じゃ。」";
        }
        if (mFinalTime < 8.f)
        {
            return "お婆さん「まあ……なんて小さな角だこと。」";
        }
        if (mFinalTime < 11.f)
        {
            return "桃太郎「……鬼の、子……。」";
        }
    }
    return {};
}

void VillageScene::UpdateFinale(float dt)
{
    const auto& phase = Phases().Current();
    const bool entered = phase != mFinalPhase;
    if (entered)
    {
        mFinalPhase = phase;
        mFinalTime = 0.f;
    }
    const float before = mFinalTime;
    mFinalTime += dt;
    const auto crossed = [&](float time) { return before < time && mFinalTime >= time; };
    const auto shot = [&](Vector3 eye, Vector3 target, float seconds)
    {
        GetApp()->GetCameraManager()->RetargetTemporaryView(mDeparture.mView, eye, target, seconds);
    };
    auto* baby = PlacedActor("SwaddledBaby").Resolve();
    auto* horns = PlacedActor("LittleHorns").Resolve();
    if (entered)
    {
        PlacedActor("CarriedPeach").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        baby->GetComponent<toy::MeshComponent>()->SetVisible(true);
        horns->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    const bool reveal = phase == "VillageReturnFinalHorns";
    const float peek = reveal ? Ease((mFinalTime - .45f) / 1.1f) : 1.f;
    const auto center = Vector3(0, 1.67f, 3.76f);
    const auto tilt = Quaternion(Vector3::UnitZ, -.53f + peek * .17f);
    const auto rotation = Quaternion::Concatenate(Quaternion(Vector3::UnitY, Math::Pi), tilt);
    const auto position = center + Vector3(0, .009f * std::sin(mFinalTime * 3.f), 0);
    baby->SetPosition(position);
    baby->SetRotation(rotation);
    baby->SetScale(1.1f);
    horns->SetPosition(position + Vector3::Transform(Vector3(0, -.13f * (1.f - peek), 0), tilt));
    horns->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitX, .32f), rotation));
    horns->SetScale(1.1f);
    if (reveal)
    {
        if (entered)
        {
            shot(center + Vector3(0, .44f, 1.32f), center + Vector3(0, .18f, 0), 0.f);
        }
        if (crossed(4.5f))
        {
            shot(Vector3(-2.3f, 2.65f, 2.35f), Vector3(.8f, 2.17f, 5), 0.f);
        }
        if (crossed(8.f))
        {
            shot(Vector3(0, 2.4f, 5.1f), Vector3(0, 2.18f, 3), 0.f);
        }
    }
}
} // namespace onitaiji
