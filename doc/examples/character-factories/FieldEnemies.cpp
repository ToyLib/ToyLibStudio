#include "KitCore/DefinitionPaths.h"
#include "FieldEnemies.h"
#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeCactoro(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::DefinitionPaths::Character("Cactoro"));
    if (!loaded)
    {
        return nullptr;
    }
    const auto& c = *loaded;

    return CreateEnemy(c, app, pos, target);
}

std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeBunny(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::DefinitionPaths::Character("Bunny"));
    if (!loaded)
    {
        return nullptr;
    }
    const auto& c = *loaded;

    return CreateEnemy(c, app, pos, target);
}

} // namespace onitaiji
