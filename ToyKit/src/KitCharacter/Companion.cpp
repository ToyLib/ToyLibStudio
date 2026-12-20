#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/Companion.h"
#include "KitCharacter/CharacterFactory.h"

namespace toy::kit::character {
CharacterCreateInfo MakeCompanionCreateInfo(const CharacterDesc& c)
{
    auto body = MakeCharacterCreateInfo(c);
    body.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY | toy::C_FOOT | toy::C_GROUND | toy::C_WALL;
    body.enableVision = true;
    body.visionFilter = EnemyBodyFilter();

    return body;
}

std::unique_ptr<TypedAgent<Character>> CreateCompanion(const CharacterDesc& c, toy::Application* app,
                                           const Vector3& pos, Prefab& leader,
                                           std::shared_ptr<runtime::CharacterDefinitions> definitions)
{
    if (!c.combat.enabled)
    {
        return nullptr;
    }
    auto registry = runtime::CharacterRegistry::ForRuntime(*app->GetAssetManager(), c, std::move(definitions));
    return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, &leader, std::move(registry));
}

} // namespace toy::kit::character
