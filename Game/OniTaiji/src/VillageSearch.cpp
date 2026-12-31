#include "VillageScene.h"
#include "Camera/OrbitCameraComponent.h"
#include "Engine/Core/Application.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "Utils/Log.h"
#include <cmath>

namespace onitaiji
{
namespace
{
struct Clue
{
    const char* id;
    const char* prompt;
    const char* hint;
};

constexpr std::array kClues{
    Clue{"BlackPetals", "黒い花びらを調べる", "村が静まり返っている　入口の桃の木を調べよう"},
    Clue{"BrokenStaff", "折れた杖を調べる", "家の前に何か落ちている"},
    Clue{"ScorchedLantern", "石灯籠の焼け跡を調べる", "参道の焼けた石灯籠を調べよう"},
    Clue{"FindGrandmother", "倒れている人に駆け寄る", "犬丸「祠の方から、かすかな息づかいがする！」"}
};
}

void VillageScene::RestoreSilentVillage()
{
    auto* granny = dynamic_cast<toy::kit::Character*>(PlacedPrefab("FallenGrandmother").Resolve());
    if (!granny || !mJoinBattle || !mPlayer)
    {
        toy::LogError("Village: missing search cast");
        RequestChange("Title");
        return;
    }
    SetLanterns(3);
    auto lighting = GetApp()->GetRenderer()->GetLightingManager();
    lighting->SetFogColor(Vector3(.27f, .075f, .095f));
    lighting->SetFogMinDist(6.f);
    lighting->SetFogMaxDist(40.f);
    ShowPillar(1.f);
    PlacedActor("OathStele").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(true);
    granny->SetCollisionEnabled(false);
    if (auto* gravity = granny->Gravity())
    {
        gravity->SetTickEnabled(false);
    }
    granny->SetRotation(Quaternion(Vector3::UnitZ, -1.57f));
    if (Phases().Current() == "GrandmotherFound")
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
    mGuardPosition = mPlayer->GetPosition() + Vector3(2.f, 0, 0);
    auto join = std::move(mJoinBattle);
    join();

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
        mClueLights[i] = glow->GetHandle();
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
    for (std::size_t i = 0; i < kClues.size(); ++i)
    {
        const auto& clue = kClues[i];
        const auto* marker = FindMarker(clue.id);
        if (mPlayer && marker && !mProgress->Inspected(clue.id) &&
            toy::kit::NearXZ(mPlayer->GetPosition(), marker->position, 3.f))
        {
            return i;
        }
    }
    return std::nullopt;
}

std::string VillageScene::SearchObjective()
{
    if (const auto nearby = NearbyClue())
    {
        return "［" + ButtonLabel(toy::Button::A) + "］" + kClues[*nearby].prompt;
    }
    for (const auto& clue : kClues)
    {
        if (!mProgress->Inspected(clue.id))
        {
            return clue.hint;
        }
    }
    return {};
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
    const bool found = index + 1 == kClues.size();
    const auto focus = FindMarker(id)->position;
    if (found)
    {
        mPlayer->SetPosition(focus + Vector3(-2.1f, 0, .4f));
        companion->SetPosition(focus + Vector3(3.2f, 0, .4f));
    }
    if (auto* glow = mClueLights[index].Resolve())
    {
        glow->GetComponent<toy::PrimitiveComponent>()->SetVisible(false);
        glow->GetComponent<toy::PointLightComponent>()->SetEnabled(false);
    }
    const auto finish = [this, index, found]()
    {
        if (found)
        {
            mProgress->FindGrandmother();
        }
        else
        {
            mProgress->Inspect(kClues[index].id);
        }
        for (std::size_t i = 0; i < mClueLights.size(); ++i)
        {
            if (auto* glow = mClueLights[i].Resolve(); glow && (found || i == index))
            {
                glow->DestroyActor();
            }
        }
    };
    if (!Dialogue()->Play(id, {"Momotaro", mPlayer->GetTargetHandle()}, {"VillageGuard", dog}, finish,
                          {.sideDistance = 7.f, .towardFirst = 1.f, .eyeHeight = 5.f, .targetHeight = 1.f}))
    {
        toy::LogError("Village: cannot inspect %s", id);
    }
}
} // namespace onitaiji
