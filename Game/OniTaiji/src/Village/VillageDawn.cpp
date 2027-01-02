#include "KitScenario/Cutscene/ShotSequence.h"
#include "VillageScene.h"
#include "../Audio/EventSound.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Utils/Log.h"

namespace onitaiji
{

void VillageScene::ReceiveDumplings()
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
    sound::kGet.Play(GetApp());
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
    const bool returning = Phases().Current().starts_with("VillageReturn");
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
        const toy::CameraPose pose{origin + (dawn ? Vector3(-5, 5, 7) : Vector3(0, 5, -8)),
                                   origin + Vector3(0, 1, 0)};
        camera->InheritView(pose.eye, pose.target);
        if (phase == "VillageDeparture")
        {
            // フェーズから直接開始した場合だけ、引き継ぐ操作視点を初期化する。
            GetApp()->GetCameraManager()->SetManualView(pose.ToViewMatrix());
        }
    }
    // 夜明けは初期カメラの右側に三獣を寄せ、お婆さんへの道を空ける。
    mDefense.mGuardPosition = origin + (dawn ? Vector3(-1.7f, 0, -.4f) : Vector3(-2, 0, 0));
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
    bird->SetPosition(origin + (dawn ? Vector3(-1.2f, 2, -2.4f) : Vector3(0, 2, -2)));
    monkey->SetPosition(origin + (dawn ? Vector3(-3.3f, 0, -1.1f) : Vector3(2, 0, 0)));
    if (returning)
    {
        auto* master = PlacedPrefab("ReturningMaster").Resolve();
        auto* grandpa = PlacedPrefab("Grandfather").Resolve();
        if (!master || !grandpa)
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
        GetActorHud().SetNameBoardsVisible(false);
        UpdateWelcome(0.f);
        return;
    }
    if (dawn)
    {
        // 会話中はシナリオが入力とカメラを管理し、会話完了による遷移を待って渡す。
        mDeparture.mDawn.WaitUntil([this]() { return Phases().Current() == "VillageCoastRoad"; })
            .Do([this]() { ReceiveDumplings(); });
        mDeparture.mDawn.Update(0.f, *GetApp()->GetCameraManager(), mDeparture.mView);
    }
    else
    {
        mDeparture.mReceived = bag && bag->Has("Kibidango");
    }
}

void VillageScene::UpdateWelcome(float dt)
{
    if (Phases().Current() == "VillageReturnPeach" || Phases().Current() == "VillageReturnNewborn" ||
        Phases().Current().starts_with("VillageReturnFinal"))
    {
        UpdatePeachHome(dt);
        return;
    }
    if (Phases().Current().starts_with("VillageReturnMorning"))
    {
        UpdateMorning(dt);
        return;
    }
    if (Phases().Current().starts_with("VillageReturnPorch"))
    {
        UpdatePorch(dt);
        return;
    }
    if (Phases().Current().starts_with("VillageReturnSupper"))
    {
        UpdateSupper(dt);
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto& phase = Phases().Current();
    if (mReturnCut.BeginPhase(Phases().Current()))
    {
        if (phase != "VillageReturn")
        {
            // 三人を囲む構図に切り替え、F9 からの開始でも同じ位置に揃える。
            auto* granny = PlacedPrefab("Grandmother").Resolve();
            auto* grandpa = PlacedPrefab("Grandfather").Resolve();
            auto* master = PlacedPrefab("ReturningMaster").Resolve();
            grandpa->SetPosition(Vector3(-1.8f, 0, 6.6f));
            master->SetPosition(Vector3(0, 0, 8.3f));
            toy::kit::FaceTowardPointXZ(*grandpa, master->GetPosition());
            toy::kit::FaceTowardPointXZ(*master, granny->GetPosition());
            toy::kit::FaceTowardPointXZ(*granny, master->GetPosition());
            PlacedPrefab("VillageHisui").Resolve()->SetPosition(Vector3(-3, 2, 10));
        }
        const auto id = phase == "VillageReturn" ? "Welcome" : phase == "VillageReturnRest" ? "Rest" : "Friends";
        auto shot = mDirection.cuts.at(id).shots.front();
        if (dt == 0.f)
        {
            shot.blend = 0.f;
        }
        toy::kit::cutscene::StageShot(mReturnCut, shot, Vector3::Zero);
        mReturnCut.Wait(shot.duration);
    }
    mReturnCut.Update(dt, *camera, mDeparture.mView);
}

bool VillageScene::InCoastExit() const
{
    const auto* exit = FindMarker("CoastExit");
    return mPlayer && exit && mDeparture.mReceived &&
        toy::kit::NearXZ(mPlayer->GetPosition(), exit->position, 3.5f);
}

void VillageScene::UpdateDeparture(float dt)
{
    const auto* exit = FindMarker("CoastExit");
    if (!exit)
    {
        return;
    }
    SetCutsceneActive(true);
    const bool arrived = mPlayer->WalkToward(exit->position, 3.5f, dt);
    if (const auto hero = Players().find(mPlayer->DefinitionId()); hero != Players().end())
    {
        const auto motions = hero->second.data.ResolveMotions();
        mPlayer->PlayAnimation(arrived ? motions.idle : motions.run);
    }
}

} // namespace onitaiji
