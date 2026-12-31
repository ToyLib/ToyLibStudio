#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Graphics/Light/PointLightComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"

namespace onitaiji
{
void VillageScene::UpdatePorch(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("ReturningMaster").Resolve());
    const auto* porch = FindMarker("PorchCenter");
    const auto* eye = FindMarker("PorchPair");
    if (!master || !mPlayer || !porch || !eye)
    {
        RequestChange("Title");
        return;
    }
    const auto center = porch->position;
    if (!mPorchReady)
    {
        if (!ApplyScenarioEnvironment("Moonlight"))
        {
            RequestChange("Title");
            return;
        }
        if (mDeparture.mView)
        {
            camera->CancelTemporaryView(mDeparture.mView);
            mDeparture.mView = 0;
        }
        if (auto* steam = mSteam.Resolve())
        {
            steam->DestroyActor();
        }
        for (const auto* id : {"SupperTable", "RiceBowl", "RasetsumaruBowl", "SupperPetal"})
        {
            auto* prop = PlacedActor(id).Resolve();
            prop->GetComponent<toy::MeshComponent>()->SetVisible(false);
            if (auto* light = prop->GetComponent<toy::PointLightComponent>())
            {
                light->SetEnabled(false);
            }
        }
        for (const auto* id : {"VillageGuard", "VillageHisui", "VillageSarukichi"})
        {
            if (auto* ally = PlacedPrefab(id).Resolve())
            {
                ally->SetVisible(false);
                ally->SetCollisionEnabled(false);
            }
        }
        // 軒桁が髷に重ならないよう、縁側の板を基準に家をひと回り広げる。
        auto* house = PlacedActor("Farmhouse1").Resolve();
        mHousePosition = house->GetPosition();
        mHouseScale = house->GetScale();
        constexpr float kHouseScale = 1.21f;
        house->SetPosition(center + (house->GetPosition() - center) * kHouseScale);
        house->SetScale(kHouseScale);
        ApplyNameBoardDistance({.maxDistance = 1.f});
        // 縁側は家の描画モデルの一部なので、板の高さに足元を固定する。
        for (auto* guest : {mPlayer, master})
        {
            guest->SetCollisionEnabled(false);
            if (auto* gravity = guest->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
            guest->SetPosition(center + Vector3(guest == master ? -1.32f : 1.32f, 0, 0));
            toy::kit::FaceTowardPointXZ(*guest, center);
        }
        if (auto* orbit = mPlayer->GetOrbitCamera())
        {
            orbit->InheritView(eye->position, center + Vector3(0, 1.6f, 0));
        }
        auto* lamp = CreateActor<toy::Actor>();
        mPorchLamp = lamp->GetHandle();
        lamp->SetPosition(center + Vector3(.4f, 1.8f, .75f));
        auto* light = lamp->CreateComponent<toy::PointLightComponent>();
        light->SetColor(Vector3(1.f, .64f, .32f));
        light->SetRadius(4.5f);
        light->SetIntensity(.85f);
        mPorchReady = true;
    }
    HideStatus();
    HoldSheathedPose();
    const bool end = Phases().Current() == "VillageReturnPorchEnd";
    if (!end && mLessonStarted)
    {
        return;
    }
    if (BeginReturnCut())
    {
        auto cut = mDirection.cuts.at(end ? "PorchEnd" : "Porch");
        if (dt == 0.f)
        {
            cut.shots.front().blend = 0.f;
        }
        toy::kit::cutscene::AppendShots(mReturnCut, cut, [center](const auto& v)
        {
            return center + Vector3(v[0], v[1], v[2]);
        }, {});
    }
    mReturnCut.Update(dt, *camera, mDeparture.mView);
}
} // namespace onitaiji
