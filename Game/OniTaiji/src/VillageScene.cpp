#include "VillageScene.h"
#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "KitGameplay/MovementUtil.h"
#include <array>
#include <algorithm>

namespace onitaiji
{

void VillageScene::BindObjectiveText()
{
    // 祖父母の両方に話を聞く各段階の目標を確認する。
    const auto& phases = Phases().Desc().phases;
    for (const auto* phase : {"Home", "OldPromise", "AskElders"})
    {
        const auto state = phases.find(phase);
        for (const auto* id : {"Grandfather", "Grandmother"})
        {
            if (state == phases.end() || std::ranges::none_of(state->second.transitions,
                [id](const auto& transition) { return transition.objective == id; }))
            {
                toy::LogError("Village: missing objective %s/%s", phase, id);
                RequestChange("Title");
                return;
            }
        }
    }

    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (phase == "Dusk")
        {
            return "……ひぐらしの声が、やんだ。";
        }
        if (phase == "BeyondShrine")
        {
            return "犬丸を追って、祠の奥から清流へ向かおう";
        }
        if (phase == "HomeAgain")
        {
            return "故郷の村　帰郷の章を終えた　自由に散策しよう";
        }
        if (phase == "OldFriends")
        {
            return "桃太郎「親友だったのに……どうして師匠はぼくに鬼退治を？」";
        }
        if (phase == "Home" || phase == "OldPromise" || phase == "AskElders")
        {
            if (auto it = goals.find("Grandfather"); it != goals.end() && it->second.Complete())
            {
                return "井戸のそばのお婆さんに話しかけよう";
            }
            if (auto it = goals.find("Grandmother"); it != goals.end() && it->second.Complete())
            {
                return "茅葺きの家の前のお爺さんに話しかけよう";
            }
            if (phase == "AskElders")
            {
                return "師匠と羅刹丸のことを、お爺さんとお婆さんに聞こう";
            }
            return phase == "Home" ? "故郷の村　お爺さんとお婆さんにただいまを言おう"
                                   : "師匠と同じ桃の紋だ……　二人に話を聞いてみよう";
        }
        if (phase == "FindShrine")
        {
            return "石灯籠をたどり、村の奥の祠を調べよう";
        }
        return {};
    });
}

namespace
{
constexpr float kExploreSeconds{12.f};
constexpr auto kDog{"InumaruCompanion"};
constexpr std::array kRoute{"LanternBend", "ShrineSide", "ShrineBack", "RiverPath"};
}

void VillageScene::DefineWorld()
{
    if (mProgress->SawRiverMemory())
    {
        SetInitialPhase("AskElders");
    }
    RegisterCast(kDog, [this](const toy::kit::MotionDesc& motions)
    {
        mBarkClip = motions.custom.at("bark");
        mRunClip = motions.chase;
    });
    SetPhaseScenarioPlayer([this](const std::string& scenario)
    {
        const auto handle = PlacedPrefab(kDog);
        auto* dog = dynamic_cast<toy::kit::Character*>(handle.Resolve());
        if (!dog || !Dialogue() || !Dialogue()->PlaySolo(scenario, {kDog, handle}))
        {
            toy::LogError("Village: cannot play %s", scenario.c_str());
            RequestChange("Title");
            return;
        }
        dog->SetDialogueMotionEnabled(true);
        dog->PlayAnimationOnce(mBarkClip);
    });
}

void VillageScene::OnCharactersPlaced()
{
    if (mPlayer && Phases().Current() == "AskElders")
    {
        if (const auto* approach = FindMarker("ShrineApproach"))
        {
            mPlayer->SetPosition(approach->position);
            if (auto* dog = PlacedPrefab(kDog).Resolve())
            {
                dog->SetPosition(approach->position + Vector3(3, 0, 0));
            }
            toy::kit::FaceTowardPointXZ(*mPlayer, Vector3(0, 0, 3));
        }
    }
}

void VillageScene::ProcessInput(const toy::InputState& input)
{
    const auto& phase = Phases().Current();
    if (phase == "Dusk" || phase == "InumaruRun")
    {
        ProcessPlayerInput({}, false);
        return;
    }
    FieldScene::ProcessInput(input);
}

void VillageScene::Update(float dt)
{
    FieldScene::Update(dt);
    if (!mPlayer || mLost || (Dialogue() && Dialogue()->IsPlaying()))
    {
        return;
    }
    if (Phases().Current() == "HomeAgain")
    {
        mWalkTime += dt;
        if (mWalkTime >= kExploreSeconds)
        {
            EmitSignal("OniTaiji.Dusk");
        }
    }
    else if (Phases().Current() == "BeyondShrine")
    {
        // 祠の正面や横で遷移せず、左右どちらから回り込んでも道に入れる。
        const auto* path = FindMarker("RiverPath");
        if (path && toy::kit::NearXZ(mPlayer->GetPosition(), path->position, 3.f))
        {
            EmitSignal("OniTaiji.GoRiver");
        }
    }
    else if (Phases().Current() == "InumaruRun")
    {
        UpdateRun(dt);
    }
}

void VillageScene::UpdateRun(float dt)
{
    auto* dog = PlacedPrefab(kDog).Resolve();
    auto* camera = GetApp()->GetCameraManager();
    if (!dog)
    {
        RequestChange("Title");
        return;
    }
    if (mWaypoint == kRoute.size())
    {
        const auto state = camera->UpdateTemporaryView(mRunView, dt);
        if (state == toy::CameraManager::ViewState::Restored || state == toy::CameraManager::ViewState::Inactive)
        {
            mRunView = 0;
            EmitSignal("OniTaiji.BeyondShrine");
        }
        return;
    }

    const auto* marker = FindMarker(kRoute[mWaypoint]);
    if (!marker)
    {
        toy::LogError("Village: missing marker %s", kRoute[mWaypoint]);
        RequestChange("Title");
        return;
    }
    // 石灯籠の内側を抜け、祠の右手から裏へ。最後は屋根の陰に隠れる。
    constexpr float kRunSpeed{6.f};
    const auto origin = dog->GetPosition();
    const auto delta = marker->position - origin;
    const float distance = delta.Length();
    const float step = kRunSpeed * dt;
    toy::kit::FaceTowardPointXZ(*dog, marker->position);
    dog->SetPosition(distance <= step ? marker->position : origin + delta * (step / distance));
    const auto focus = dog->GetPosition() + Vector3(0, 1, 0);
    const Vector3 eye(0, 5.6f, std::max(-12.f, focus.z + 7.f));
    if (!mRunView)
    {
        dog->CrossFadeAnimation(mRunClip, .12f);
        mRunView = camera->BeginTemporaryView(eye, focus, 0.f);
    }
    else
    {
        camera->RetargetTemporaryView(mRunView, eye, focus, 0.f);
    }
    camera->UpdateTemporaryView(mRunView, dt);
    if (distance <= step)
    {
        ++mWaypoint;
        if (mWaypoint == kRoute.size())
        {
            camera->ReturnTemporaryView(mRunView, .65f);
        }
    }
}

void VillageScene::UnloadScene()
{
    if (mRunView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mRunView);
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
