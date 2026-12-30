#include "StoryScene.h"
#include "KitCharacter/Character.h"
#include "KitStudio/AssetReferences.h"
#include "TitleScene.h"
#include "Guardians.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitScene/CastActor.h"
#include "Utils/Log.h"

namespace onitaiji
{

void StoryScene::DefineUI()
{
    // 準備失敗と PhaseStart での再生失敗はどちらもタイトルへ戻す。
    const auto returnToTitle = [this]
    {
        RequestChange(TitleScene::SceneID);
    };
    if (!SetupStagedDialogue(returnToTitle))
    {
        returnToTitle();
    }
}

void EndingScene::Update(float)
{
    if (Phases().Current() == "Night" && !mNightReady)
    {
        // 暗転中に配役と照明を切り替え、台詞が始まる前から師匠を映す。
        auto* master = PlacedPrefab("Master").Resolve();
        const auto* eye = FindMarker("MasterCloseUp");
        const auto target = master ? master->FindMarkerWorldPosition("Camera") : std::nullopt;
        if (!eye || !target || !ApplyScenarioEnvironment("Moonlight") || !UseFixedCamera(eye->position, *target))
        {
            RequestChange(TitleScene::SceneID);
            return;
        }
        // 夜の単独演出中は会話の待機姿勢に戻さず、腕と表情の演技を続ける。
        master->GetActorHandle().Resolve()->SetUpdateWhilePaused(true);
        try
        {
            const toy::kit::DefinitionFiles files(Paths(), toy::kit::DefinitionPaths::Characters);
            const auto data = toy::kit::character::ReadCharacterAsset(Paths(), files.Require("Master"));
            const auto& clips = data.motions.custom;
            if (auto it = clips.find("regret"); it != clips.end())
            {
                mRegretClip = it->second;
            }
            if (auto* actor = dynamic_cast<toy::kit::Character*>(master))
            {
                if (auto it = clips.find("inspectArm"); it != clips.end())
                {
                    actor->PlayAnimationOnce(it->second, data.motions.idle);
                }
            }
        }
        catch (const std::exception& error)
        {
            toy::LogError("MasterNight: %s", error.what());
        }
        mNightReady = true;
    }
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
    // 決戦時の残り HP に関係なく、三人とも入力や戦闘 AI のない演者として迎える。
    for (const auto& guardian : kGuardians)
    {
        RegisterNPC(guardian.companion, [this, id = guardian.companion](
            toy::Application* app, const Vector3& position, toy::kit::Prefab*) -> std::unique_ptr<toy::kit::IAgent>
        {
            try
            {
                const auto data = toy::kit::character::ReadCharacterAsset(Paths(), toy::kit::DefinitionPaths::Character(id));
                if (!toy::kit::character::ValidCharacterModel(*app, data))
                {
                    return nullptr;
                }
                auto desc = toy::kit::character::MakeNPCCreateInfo(data);
                desc.displayName.clear();
                return std::make_unique<toy::kit::CastActor>(app, desc, position);
            }
            catch (const std::exception& error)
            {
                // 仲間の表示に失敗しても、台詞と帰還は最後まで進める。
                toy::LogError("Ending: %s: %s", id, error.what());
                return nullptr;
            }
        });
    }
}

} // namespace onitaiji
