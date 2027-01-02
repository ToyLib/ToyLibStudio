#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "Environment/TimeOfDaySystem.h"
#include "Utils/Log.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
namespace
{
using Clue = toy::kit::QuestObjective;
constexpr std::array kClues{
    Clue{"BlackPetals", "黒い花びらを調べる", "村が静まり返っている　入口の桃の木を調べよう"},
    Clue{"BrokenStaff", "折れた杖を調べる", "家の前に何か落ちている"},
    Clue{"ScorchedLantern", "石灯籠の焼け跡を調べる", "参道の焼けた石灯籠を調べよう"},
    Clue{"FindGrandmother", "倒れている人に駆け寄る", "犬丸「祠の方から、かすかな息づかいがする！」", 3.f, true}
};
}

void VillageScene::RestoreSilentVillage()
{
    auto* granny = dynamic_cast<toy::kit::Character*>(PlacedPrefab("FallenGrandmother").Resolve());
    const auto* shrine = FindMarker("FindGrandmother");
    if (!granny || !mDefense.mDefenders.Pending("VillageGuard") || !mPlayer || !shrine)
    {
        toy::LogError("Village: missing search cast");
        RequestChange("Title");
        return;
    }
    SetLanterns(3);
    // F9 からの開始でもフェーズ固有の時刻を維持する。
    auto* clock = GetApp()->GetTimeOfDaySystem();
    const auto hour = clock->GetHour();
    const auto minute = clock->GetMinute();
    if (!ApplyScenarioEnvironment("SilentVillage"))
    {
        toy::LogError("Village: missing SilentVillage environment");
        RequestChange("Title");
        return;
    }
    clock->SetTime(hour, minute);
    ShowPillar(1.f);
    PlacedActor("OathStele").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(true);
    granny->SetCollisionEnabled(false);
    if (auto* gravity = granny->Gravity())
    {
        gravity->SetTickEnabled(false);
    }
    if (mProgress->GrandmotherHealed())
    {
        granny->SetPosition(shrine->position);
        toy::kit::FaceTowardPointXZ(*granny, shrine->position + Vector3(-1.8f, 0, 1.6f));
    }
    else
    {
        granny->SetRotation(Quaternion(Vector3::UnitZ, -1.57f));
    }
    if (mProgress->GrandmotherFound())
    {
        mPlayer->SetPosition(Vector3(-1.8f, 0, -14.f));
        toy::kit::FaceTowardPointXZ(*mPlayer, granny->GetPosition());
    }
    else
    {
        mPlayer->SetPosition(Vector3(0, 0, 12.f));
    }
    // 村の入口から参道の奥を見る。逆向きでは祠の屋根が倒れた祖母を隠す。
    if (auto* camera = mPlayer->GetOrbitCamera())
    {
        const auto origin = mPlayer->GetPosition();
        camera->InheritView(origin + Vector3(0, 7.f, 9.f), origin + Vector3(0, 1.f, -2.f));
    }
    mDefense.mGuardPosition = mProgress->GrandmotherFound()
        ? shrine->position + Vector3(3.2f, 0, .4f)
        : mPlayer->GetPosition() + Vector3(2.f, 0, 0);
    mDefense.mDefenders.Deploy("VillageGuard", mDefense.mGuardPosition);

    for (std::size_t i = 0; i < kClues.size(); ++i)
    {
        const auto& clue = kClues[i];
        const auto* marker = FindMarker(clue.id);
        if (!marker)
        {
            toy::LogError("Village: missing clue %s", clue.id);
            RequestChange("Title");
            return;
        }
        const auto pos = marker->position;
        if (i == 0)
        {
            // 木の下から家の方へ、黒ずんだ花びらが散っている。
            for (int n = 0; n < 26; ++n)
            {
                auto* petal = CreateActor<toy::Actor>();
                petal->SetPosition(pos + Vector3(.85f * std::sin(n * 4.f), .045f, -.14f * n));
                auto* mesh = petal->CreateComponent<toy::PrimitiveComponent>();
                mesh->SetSphere(.11f, 8, 4);
                mesh->SetAxisScale(Vector3(.7f, .25f, 1.4f));
                mesh->SetColor(Vector3(.06f, .013f, .07f));
            }
        }
        else if (i == 1)
        {
            for (float side : {-1.f, 1.f})
            {
                auto* stick = CreateActor<toy::Actor>();
                stick->SetPosition(pos + Vector3(side * .59f, .11f, .14f));
                stick->SetRotation(Quaternion(Vector3::UnitY, -.25f * side));
                auto* wood = stick->CreateComponent<toy::PrimitiveComponent>();
                wood->SetBox(Vector3(1.f, .15f, .15f));
                wood->SetColor(Vector3(.4f, .17f, .055f));
                auto* band = stick->CreateComponent<toy::PrimitiveComponent>();
                band->SetBox(Vector3(.12f, .18f, .18f));
                band->SetLocalPositon(Vector3(.32f * side, 0, 0));
                band->SetColor(Vector3(.95f, .62f, .17f));
            }
        }
        else if (i == 2)
        {
            auto* scar = CreateActor<toy::Actor>();
            scar->SetPosition(pos + Vector3(0, 2.f, .39f));
            scar->SetRotation(Quaternion(Vector3::UnitZ, .785f));
            for (float side : {-1.f, 1.f})
            {
                for (bool horizontal : {false, true})
                {
                    auto* line = scar->CreateComponent<toy::PrimitiveComponent>();
                    line->SetBox(horizontal ? Vector3(.36f, .04f, .02f) : Vector3(.04f, .36f, .02f));
                    line->SetLocalPositon(horizontal ? Vector3(0, side * .16f, 0) : Vector3(side * .16f, 0, 0));
                    line->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
                    line->SetColor(Vector3(.87f, .22f, .07f));
                }
            }
        }
        if (mProgress->GrandmotherFound() || mProgress->Inspected(clue.id))
        {
            continue;
        }
        auto* glow = CreateActor<toy::Actor>();
        glow->SetPosition(pos + Vector3(0, i == 2 ? 2.9f : .85f, 0));
        mSearch.mClueLights[i] = glow->GetHandle();
        auto* spark = glow->CreateComponent<toy::PrimitiveComponent>();
        spark->SetSphere(.085f);
        spark->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
        spark->SetColor(Vector3(1.f, .82f, .4f));
        auto* light = glow->CreateComponent<toy::PointLightComponent>();
        light->SetColor(Vector3(1.f, .65f, .32f));
        light->SetRadius(2.f);
        light->SetIntensity(1.5f);
    }
}

std::optional<std::size_t> VillageScene::NearbyClue()
{
    if (!mPlayer)
    {
        return std::nullopt;
    }
    return mProgress->VillageSearch().Nearby(kClues, mPlayer->GetPosition(), [this](const char* id) -> std::optional<Vector3>
    {
        if (const auto* marker = FindMarker(id))
        {
            return marker->position;
        }
        return std::nullopt;
    });
}

std::string VillageScene::SearchObjective()
{
    if (const auto nearby = NearbyClue())
    {
        return "［" + ButtonLabel(toy::InputAction::Confirm) + "］" + kClues[*nearby].prompt;
    }
    if (const auto next = mProgress->VillageSearch().Next(kClues))
    {
        return kClues[*next].hint;
    }
    return {};
}

void VillageScene::FrameGrandmother(const toy::kit::StageView& view)
{
    auto* orbit = mPlayer->GetOrbitCamera();
    if (!orbit || !Dialogue() || !Dialogue()->PrepareReturnView(*orbit, view.eye, view.target))
    {
        toy::LogWarn("Village: cannot prepare grandmother return view");
    }
}

void VillageScene::InspectClue(std::size_t index)
{
    const auto dog = PlacedPrefab("VillageGuard");
    auto* companion = dog.Resolve();
    if (!companion || !Dialogue())
    {
        return;
    }
    const auto* id = kClues[index].id;
    const bool found = kClues[index].finishesQuest;
    const auto focus = FindMarker(id)->position;
    if (found)
    {
        const auto* stage = FindStaging(id);
        if (!stage || !stage->firstXZ || !stage->secondXZ || !stage->returnView)
        {
            toy::LogError("Village: missing staging for %s", id);
            return;
        }
        const auto& heroXZ = *stage->firstXZ;
        const auto& dogXZ = *stage->secondXZ;
        mPlayer->SetPosition(focus + Vector3(heroXZ[0], 0, heroXZ[1]));
        companion->SetPosition(focus + Vector3(dogXZ[0], 0, dogXZ[1]));
        FrameGrandmother(*stage->returnView);
    }
    if (auto* glow = mSearch.mClueLights[index].Resolve())
    {
        glow->GetComponent<toy::PrimitiveComponent>()->SetVisible(false);
        glow->GetComponent<toy::PointLightComponent>()->SetEnabled(false);
    }
    const auto finish = [this, index, found]()
    {
        mProgress->Inspect(kClues[index].id);
        if (found)
        {
            mProgress->FindGrandmother();
        }
        for (std::size_t i = 0; i < mSearch.mClueLights.size(); ++i)
        {
            if (auto* glow = mSearch.mClueLights[i].Resolve(); glow && (found || i == index))
            {
                glow->DestroyActor();
            }
        }
    };
    if (!Dialogue()->Play(id, {"Momotaro", mPlayer->GetTargetHandle()}, {"VillageGuard", dog}, finish))
    {
        toy::LogError("Village: cannot inspect %s", id);
    }
}

bool VillageScene::NearGrandmother()
{
    const auto* granny = PlacedPrefab("FallenGrandmother").Resolve();
    return mPlayer && !mPlayer->IsDefeated() && granny && mProgress->PeachPowersUnlocked() &&
        toy::kit::NearXZ(mPlayer->GetPosition(), granny->GetPosition(), 3.f);
}

void VillageScene::BeginRecovery()
{
    const auto* marker = FindMarker("FindGrandmother");
    auto* dog = PlacedPrefab("VillageGuard").Resolve();
    const auto* stage = FindStaging("GrandmotherAwakens");
    if (!marker || !dog || !Dialogue() || !stage || !stage->firstXZ || !stage->secondXZ ||
        !stage->returnView || !stage->motion)
    {
        toy::LogError("Village: missing recovery cast or marker");
        return;
    }
    const auto center = marker->position;
    const auto& heroXZ = *stage->firstXZ;
    const auto& dogXZ = *stage->secondXZ;
    mPlayer->SetPosition(center + Vector3(heroXZ[0], 0, heroXZ[1]));
    dog->SetPosition(center + Vector3(dogXZ[0], 0, dogXZ[1]));
    toy::kit::FaceTowardPointXZ(*mPlayer, center);
    toy::kit::FaceTowardPointXZ(*dog, center);
    FrameGrandmother(*stage->returnView);
    PlayStageSound(*stage);
    if (stage->particles && !stage->particles->intro.empty())
    {
        PlayParticle(stage->particles->intro, center + Vector3(0, stage->particles->height, 0));
    }
    mSearch.mRecovery.Reset();
    mSearch.mRecovery.Wait(stage->motion->delay).Tween(stage->motion->duration,
        [handle = PlacedPrefab("FallenGrandmother"), center](float t)
    {
        if (auto* granny = handle.Resolve())
        {
            // 頭の位置が飛ばないよう足元も動かして身を起こす。
            const float angle = 1.57f * (1.f - t * t * (3.f - 2.f * t));
            granny->SetPosition(center + Vector3(-std::sin(angle), .52f * std::sin(angle), 0));
            granny->SetRotation(Quaternion(Vector3::UnitZ, -angle));
        }
    });
    mSearch.mRecovery.Update(0.f, *GetApp()->GetCameraManager(), mSearch.mView);
}

void VillageScene::UpdateRecovery(float dt)
{
    const auto handle = PlacedPrefab("FallenGrandmother");
    auto* granny = handle.Resolve();
    if (!granny)
    {
        mSearch.mRecovery.Reset();
        return;
    }
    if (!mSearch.mRecovery.Update(dt, *GetApp()->GetCameraManager(), mSearch.mView))
    {
        return;
    }
    const auto center = FindMarker("FindGrandmother")->position;
    toy::kit::FaceTowardPointXZ(*granny, mPlayer->GetPosition());
    const auto* stage = FindStaging("GrandmotherAwakens");
    if (!stage)
    {
        toy::LogError("Village: missing GrandmotherAwakens staging");
        return;
    }
    const auto particles = stage->particles;
    const auto finish = [this, particles, handle]()
    {
        if (auto* actor = handle.Resolve(); actor && particles && !particles->end.empty())
        {
            PlayParticle(particles->end, actor->GetPosition());
        }
        mProgress->HealGrandmother();
    };
    if (!Dialogue()->Play("GrandmotherAwakens", {"Momotaro", mPlayer->GetTargetHandle()},
                          {"FallenGrandmother", handle}, finish))
    {
        toy::LogError("Village: cannot play GrandmotherAwakens");
        granny->SetPosition(center + Vector3(-1.f, .52f, 0));
        granny->SetRotation(Quaternion(Vector3::UnitZ, -1.57f));
        return;
    }
    if (particles && !particles->start.empty())
    {
        PlayParticle(particles->start, granny->GetPosition());
    }
}
} // namespace onitaiji
