#include "KitCharacter/CharacterRuntime.h"
#include "KitStudio/StudioPaths.h"
#include "KitCharacter/Companion.h"
#include "KitCharacter/CharacterFactory.h"

namespace toy::kit::character {
CharacterDesc MakeCompanionDesc(const CharacterData& c)
{
    auto body = MakeCharacterDesc(c);
    body.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY | toy::C_FOOT | toy::C_GROUND | toy::C_WALL;
    body.enableVision = true;
    body.visionFilter = EnemyBodyFilter();

    return body;
}

std::unique_ptr<TypedAgent<Character>> CreateCompanion(const CharacterData& c, toy::Application* app,
                                           const Vector3& pos, Prefab& leader,
                                           std::shared_ptr<runtime::CharacterDefinitions> definitions)
{
    if (!c.hasCombat || !c.companion.ValidRegroup()) return nullptr;
    auto registry = runtime::CharacterRegistry::ForProject(StudioPaths::Base(*app->GetAssetManager()), c, std::move(definitions));
    return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, &leader, std::move(registry));
}

} // namespace toy::kit::character
