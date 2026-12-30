#include "StoryScene.h"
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
        mNightReady = true;
    }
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
