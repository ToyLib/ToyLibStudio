#include "Utils/Log.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitStudio/StudioPaths.h"
#include "KitScene/IScene.h"
#include "KitPrefab/Prefab.h"

namespace toy::kit {

const char* IScene::PlayerIssue(const std::string& id) const
{
    const auto it = Players().find(id);
    if (it == Players().end()) return "missing Player definition";
    if (mPlayerRequiresCombat && !it->second.hasCombat) return "Player requires combat";
    return nullptr;
}

Character* IScene::SpawnLayoutPlayer(const std::string& fallback, const PlayerSpawnDesc& desc)
{
    if (mCharacters.Player()) return nullptr;
    mLayoutPlayerDefault = fallback;
    mPlayerRequiresCombat = desc.requiresCombat;
    const auto* item = mLayout && mLayout->player ? &*mLayout->player : nullptr;
    const auto& id = item && !item->type.empty() ? item->type : fallback;
    if (const auto* issue = PlayerIssue(id))
    {
        toy::LogError("Scene %s [%s]: %s", GetSceneID(), id.c_str(), issue);
        return nullptr;
    }
    auto data = character::LoadForRole(*mApp, Players().at(id).path, character::CharacterRole::Player);
    if (!data || (RequiresStateGraph() && data->stateGraph.empty())) return nullptr;
    // カタログ走査後に定義が編集された場合も生成前に確認する。
    if (desc.requiresCombat && !data->hasCombat)
    {
        toy::LogError("Scene %s [%s]: Player requires combat", GetSceneID(), id.c_str());
        return nullptr;
    }
    const auto placement = item ? AgentPlacement{item->position, item->rotation, item->scale}
                                : desc.fallbackPlacement;
    std::unique_ptr<IAgent> player;
    try
    {
        if (!data->stateGraph.empty())
        {
            runtime::CharacterRegistry registry;
            ConfigureRuntime(registry);
            if (registry.behaviors.empty())
                registry = runtime::CharacterRegistry::ForProject(StudioPaths::Base(*mApp->GetAssetManager()), *data);
            player = std::make_unique<runtime::CharacterRuntime>(mApp, *data, placement, nullptr, std::move(registry));
        }
        else player = character::CreatePlayer(*data, mApp, placement, desc.behavior);
    }
    catch (const std::exception& e)
    {
        toy::LogError("Scene %s [%s]: %s", GetSceneID(), id.c_str(), e.what());
        return nullptr;
    }
    if (!player) return nullptr;
    auto* body = static_cast<Character*>(&player->GetBody());
    return mCharacters.OwnPlayer(std::move(player), true) ? body : nullptr;
}

} // namespace toy::kit
