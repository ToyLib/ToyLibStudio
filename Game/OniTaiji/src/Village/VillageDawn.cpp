#include "VillageScene.h"
#include "../Audio/EventSound.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Utils/Log.h"

namespace onitaiji
{

void VillageScene::ReceiveDumplings(bool restoring)
{
    if (mDeparture.mReceived)
    {
        return;
    }
    if (!bag || !bag->Add("Kibidango", StoryProgress::kDepartureDumplings))
    {
        toy::LogError("Village: cannot give Kibidango");
        RequestChange("Title");
        return;
    }
    mDeparture.mReceived = true;
    if (!restoring)
    {
        sound::kGet.Play(GetApp());
    }
}

void VillageScene::RestoreDawn()
{
    const auto* road = FindMarker("CoastRoad");
    const auto* exit = FindMarker("CoastExit");
    auto* granny = PlacedPrefab("Grandmother").Resolve();
    if (!road || !exit || !granny || !mPlayer)
    {
        toy::LogError("Village: missing dawn placement");
        RequestChange("Title");
        return;
    }
    const bool returning = Phases().Current() == "VillageReturn";
    if (!returning && !ApplyScenarioEnvironment("Dawn"))
    {
        toy::LogError("Village: missing dawn environment");
        RequestChange("Title");
        return;
    }
    mProgress->RestoreActThree();
    SetLanterns(3);
    ShowPillar(returning ? 0.f : 1.f);
    PlacedActor("OathStele").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(true);
    const auto& phase = Phases().Current();
    const bool dawn = phase == "VillageDawn";
    const auto origin = returning ? Vector3(0, 0, 10) :
        phase == "VillageDeparture" ? road->position : Vector3(5, 0, 4);
    mPlayer->SetPosition(origin);
    toy::kit::FaceTowardPointXZ(*mPlayer, dawn ? granny->GetPosition() : exit->position);
    if (auto* camera = mPlayer->GetOrbitCamera())
    {
        camera->InheritView(origin + (dawn ? Vector3(-5, 5, 7) : Vector3(0, 5, -8)), origin + Vector3(0, 1, 0));
    }
    mDefense.mGuardPosition = origin + Vector3(-2, 0, 0);
    JoinBattle();
    JoinDefenders();
    mRetryPhase.clear();
    auto* bird = PlacedPrefab("VillageHisui").Resolve();
    auto* monkey = PlacedPrefab("VillageSarukichi").Resolve();
    if (!bird || !monkey || !PlacedPrefab("VillageGuard").Resolve())
    {
        toy::LogError("Village: missing dawn party");
        RequestChange("Title");
        return;
    }
    bird->SetPosition(origin + Vector3(0, 2, -2));
    monkey->SetPosition(origin + Vector3(2, 0, 0));
    if (returning)
    {
        auto* master = PlacedPrefab("ReturningMaster").Resolve();
        auto* grandpa = PlacedPrefab("Grandfather").Resolve();
        if (!master || !grandpa || (mDirectStart && !bag->Add("Kibidango", StoryProgress::kReturnDumplings)))
        {
            RequestChange("Title");
            return;
        }
        mProgress->ReturnFromIsland();
        granny->SetPosition(Vector3(0, 0, 5));
        grandpa->SetPosition(origin + Vector3(-1.5f, 0, 2));
        master->SetPosition(origin + Vector3(1.5f, 0, 2));
        toy::kit::FaceTowardPointXZ(*granny, origin);
        for (auto* person : {grandpa, master, static_cast<toy::kit::Prefab*>(mPlayer)})
        {
            toy::kit::FaceTowardPointXZ(*person, granny->GetPosition());
        }
        ApplyNameBoardDistance({.maxDistance = 1.f});
        mDeparture.mView = GetApp()->GetCameraManager()->BeginTemporaryView(
            Vector3(8, 5, 3), Vector3(0, 1.3f, 9), 0.f);
        return;
    }
    if (dawn)
    {
        ConnectSlot(toy::kit::Events::Scenario::Finished, [this](const toy::kit::Event& event)
        {
            if (std::get<std::string>(event.payload.at("eventID")) == "DawnDumplings")
            {
                ReceiveDumplings(false);
            }
        });
    }
    else
    {
        ReceiveDumplings(true);
    }
}

bool VillageScene::NearCoastRoad() const
{
    const auto* road = FindMarker("CoastRoad");
    return mPlayer && road && mDeparture.mReceived &&
        toy::kit::NearXZ(mPlayer->GetPosition(), road->position, 3.5f);
}

void VillageScene::UpdateDeparture(float dt)
{
    const auto* exit = FindMarker("CoastExit");
    if (!exit)
    {
        return;
    }
    if (!mDeparture.mStarted)
    {
        mDeparture.mStarted = true;
        auto* camera = GetApp()->GetCameraManager();
        mDeparture.mView = camera->BeginTemporaryView(exit->position + Vector3(5, 5, 3),
                                                     exit->position + Vector3(0, 1, -4), .6f);
    }
    if (mDeparture.mView)
    {
        GetApp()->GetCameraManager()->UpdateTemporaryView(mDeparture.mView, dt);
    }
    const bool arrived = mPlayer->WalkToward(exit->position, 3.5f, dt);
    if (const auto hero = Players().find(mPlayer->DefinitionId()); hero != Players().end())
    {
        const auto motions = hero->second.data.ResolvePlayerMotions();
        mPlayer->PlayAnimation(arrived ? motions.idle : motions.run);
    }
}

} // namespace onitaiji
