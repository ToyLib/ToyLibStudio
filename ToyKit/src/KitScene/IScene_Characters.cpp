#include "Utils/Log.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitScene/IScene.h"
#include "KitWorld/Prefab/Prefab.h"

namespace toy::kit {

const char* IScene::PlayerIssue(const std::string& id) const
{
    const auto it = Players().find(id);
    if (it == Players().end())
    {
        return "missing Player definition";
    }
    if (mPlayerRequiresCombat && !it->second.hasCombat)
    {
        return "Player requires combat";
    }
    return nullptr;
}

Character* IScene::SpawnLayoutPlayer(const std::string& fallback, const PlayerSpawnDesc& desc)
{
    if (mCharacters.Player())
    {
        return nullptr;
    }
    mLayoutPlayerDefault = fallback;
    mPlayerRequiresCombat = desc.requiresCombat;
    const auto* layout = GetSceneLayoutDesc();
    const auto* item = layout && layout->player ? &*layout->player : nullptr;
    const auto& id = item && !item->type.empty() ? item->type : fallback;
    if (const auto* issue = PlayerIssue(id))
    {
        toy::LogError("Scene %s [%s]: %s", GetSceneID(), id.c_str(), issue);
        return nullptr;
    }
    const auto* resolved = mCharacters.PlayerTemplate(id);
    if (!resolved || !character::ValidCharacterModel(*mApp, resolved->data))
    {
        toy::LogError("Scene %s [%s]: Invalid player definition or model", GetSceneID(), id.c_str());
        return nullptr;
    }
    const auto placement = item ? AgentPlacement{item->position, item->rotation, item->scale}
                                : desc.fallbackPlacement;
    std::unique_ptr<IAgent> player;
    try
    {
        player = std::make_unique<runtime::CharacterRuntime>(mApp, resolved->Instantiate(), placement, nullptr);
    }
    catch (const std::exception& e)
    {
        toy::LogError("Scene %s [%s]: %s", GetSceneID(), id.c_str(), e.what());
        return nullptr;
    }
    if (!player)
    {
        return nullptr;
    }
    auto* body = static_cast<Character*>(&player->GetBody());
    return mCharacters.OwnPlayer(std::move(player), true) ? body : nullptr;
}

} // namespace toy::kit
