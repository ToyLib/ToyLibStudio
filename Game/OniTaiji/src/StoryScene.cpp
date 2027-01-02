#include "StoryScene.h"
#include "Engine/Core/Application.h"
#include "KitCharacter/Character.h"
#include "TitleScene.h"
#include "Guardians.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitScene/CastActor.h"
#include "Utils/Log.h"
#include <utility>

namespace onitaiji
{

void StoryScene::DefineUI()
{
    GetActorHud().ShowNameBoardsWhen([this]
    {
        return Phases().CurrentType() != toy::kit::PhaseType::Cutscene;
    });
    mPlay = PrepareStagedDialogue();
    if (!mPlay)
    {
        RequestChange(TitleScene::SceneID);
        return;
    }
    // PhaseStart の待ち時間は KitScenario/Phase に任せ、開始通知を受けたフレームで再生する。
    SetPhaseScenarioPlayer([this](const std::string& scenario)
    {
        mScenario = scenario;
    });
}

void StoryScene::Update(float dt)
{
    if (!mPlay)
    {
        return;
    }
    if (mPhase != Phases().Current())
    {
        mPhase = Phases().Current();
        mStory.Reset();
        StagePhase(mStory);
        mStory.WaitUntil([this]() { return !mScenario.empty(); }).Do([this]()
        {
            if (!mPlay(std::exchange(mScenario, std::string{})))
            {
                RequestChange(TitleScene::SceneID);
            }
        });
    }
    mStory.Update(dt, *GetApp()->GetCameraManager(), mView);
}

void StoryScene::UnloadScene()
{
    mStory.Reset();
    mScenario.clear();
    mPhase.clear();
    mPlay = {};
}

void EndingScene::StagePhase(toy::kit::cutscene::Cutscene& timeline)
{
    if (Phases().Current() != "Night")
    {
        return;
    }
    timeline.Do([this]()
    {
        // 暗転中に配役と照明を切り替え、台詞が始まる前から師匠を映す。
        auto* master = dynamic_cast<toy::kit::Character*>(PlacedPrefab("Master").Resolve());
        const auto* eye = FindMarker("MasterCloseUp");
        const auto target = master ? master->FindMarkerWorldPosition("Camera") : std::nullopt;
        if (!eye || !target || !ApplyScenarioEnvironment("Moonlight") || !UseFixedCamera(eye->position, *target))
        {
            RequestChange(TitleScene::SceneID);
            return;
        }
        // 夜の単独演出中は会話の待機姿勢に戻さず、腕と表情の演技を続ける。
        master->SetDialogueMotionEnabled(true);
        try
        {
            const auto data = toy::kit::character::ReadCharacterAsset(Paths(), mCharacterFiles->Require("Master"));
            const auto& clips = data.motions.custom;
            if (auto it = clips.find("regret"); it != clips.end())
            {
                mRegretClip = it->second;
            }
            if (auto it = clips.find("inspectArm"); it != clips.end())
            {
                master->PlayAnimationOnce(it->second, data.ResolveMotions().idle);
            }
        }
        catch (const std::exception& error)
        {
            toy::LogError("MasterNight: %s", error.what());
        }
    });
}

bool EndingScene::ApplyScenarioEnvironment(const std::string& id, float duration)
{
    if (!StoryScene::ApplyScenarioEnvironment(id, duration))
    {
        return false;
    }
    // 最後の台詞で下から光が差すのに合わせて、師匠が目を開く。
    if (mRegretClip && id == "Apology")
    {
        if (auto* master = PlacedPrefab("Master").Resolve())
        {
            master->CrossFadeAnimation(*mRegretClip, duration);
        }
        mRegretClip.reset();
    }
    return true;
}

void EndingScene::DefineWorld()
{
    mCharacterFiles.emplace(Paths(), toy::kit::DefinitionPaths::Characters);
    // 帰還を迎える二人と仲間には戦闘や自律移動をさせない。
    const auto registerCast = [this](const std::string& id, bool welcome)
    {
        RegisterNPC(id, [this, id, welcome](
            toy::Application* app, const Vector3& position, toy::kit::Prefab*) -> std::unique_ptr<toy::kit::IAgent>
        {
            try
            {
                const auto data = toy::kit::character::ReadCharacterAsset(Paths(), mCharacterFiles->Require(id));
                if (!toy::kit::character::ValidCharacterModel(*app, data))
                {
                    return nullptr;
                }
                auto desc = toy::kit::character::MakeNPCCreateInfo(data);
                if (welcome)
                {
                    desc.idleClip = data.motions.custom.at("welcome");
                }
                return std::make_unique<toy::kit::CastActor>(app, desc, position);
            }
            catch (const std::exception& error)
            {
                // 仲間の表示に失敗しても、台詞と帰還は最後まで進める。
                toy::LogError("Ending: %s: %s", id.c_str(), error.what());
                return nullptr;
            }
        });
    };
    for (const auto& guardian : kGuardians)
    {
        registerCast(guardian.companion, false);
    }
    registerCast("Grandfather", true);
    registerCast("Grandmother", true);
}

} // namespace onitaiji
