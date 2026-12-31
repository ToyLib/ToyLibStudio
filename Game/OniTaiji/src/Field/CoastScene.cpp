#include "CoastScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Utils/Log.h"
#include <cmath>

namespace onitaiji
{

void CoastScene::OnLayoutLoaded()
{
    // 海岸では配置した三獣全員が同行する。村を経由しない F9 のときだけ出発時点を復元。
    if (!mDirectStart)
    {
        return;
    }
    mProgress->RestoreActThree();
    if (!bag || !bag->Add("Kibidango", StoryProgress::kDepartureDumplings))
    {
        toy::LogError("Coast: cannot restore provisions");
        RequestChange("Title");
    }
}

void CoastScene::OnCharactersPlaced()
{
    const auto* horizon = FindMarker("Horizon");
    auto* boat = PlacedActor("CoastBoat").Resolve();
    auto* surf = PlacedActor("CoastSurf").Resolve();
    if (!mPlayer || !horizon || !FindMarker("Pier") || !boat || !surf)
    {
        toy::LogError("Coast: missing shore placement");
        RequestChange("Title");
        return;
    }
    mBoatOrigin = boat->GetPosition();
    mSurfOrigin = surf->GetPosition();
    if (auto* camera = mPlayer->GetOrbitCamera())
    {
        const auto origin = mPlayer->GetPosition();
        // 仲間の向こうに鬼ヶ島の双峰が見えるよう、視線を水平線側に寄せる。
        const auto forward = toy::kit::DirectionTowardPointXZ(*mPlayer, horizon->position);
        camera->InheritView(origin + Vector3(0, 5.5f, 9), origin + forward * 7.f + Vector3(0, 2.8f, 0));
    }
}

void CoastScene::BindObjectiveText()
{
    Hud().BindText("Objective", [this]() -> std::string
    {
        if (mReachedPier)
        {
            return "黒潮の浜　犬丸「桃太郎、海の色が……。島の方から、あの霧の匂いがする」";
        }
        return "黒潮の浜　朱の幟を目印に、桟橋の舟を見に行こう";
    });
}

void CoastScene::Update(float dt)
{
    FieldScene::Update(dt);
    mTide = std::fmod(mTide + dt * 1.6f, 2.f * Math::Pi);
    if (auto* boat = PlacedActor("CoastBoat").Resolve())
    {
        boat->SetPosition(mBoatOrigin + Vector3(0, .085f * std::sin(mTide), .12f * std::cos(mTide)));
        boat->SetRotation(Quaternion(Vector3::UnitZ, .045f * std::cos(mTide)));
    }
    if (auto* surf = PlacedActor("CoastSurf").Resolve())
    {
        surf->SetPosition(mSurfOrigin + Vector3(.25f * std::cos(mTide), 0, .32f * std::sin(mTide)));
    }
    const auto* pier = FindMarker("Pier");
    if (mPlayer && pier && toy::kit::NearXZ(mPlayer->GetPosition(), pier->position, 3.f))
    {
        mReachedPier = true;
    }
}

} // namespace onitaiji
