#include "KitCore/DefinitionPaths.h"
#include "SnowEnemies.h"
#include "KitCharacter/CharacterFactory.h"

namespace onitaiji {

// 素早く踏み込み、攻撃後はすぐ離れることが多い。
std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeDino(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::DefinitionPaths::Character("Dino"));
    if (!loaded)
    {
        return nullptr;
    }
    const auto& c = *loaded;

    return CreateEnemy(c, app, pos, target);
}

// 遅いが退きにくく、踏みとどまって戦う。
std::unique_ptr<toy::kit::TypedAgent<toy::kit::Character>> MakeOrc(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = toy::kit::character::LoadCharacter(*app, toy::kit::DefinitionPaths::Character("Orc"));
    if (!loaded)
    {
        return nullptr;
    }
    const auto& c = *loaded;

    return CreateEnemy(c, app, pos, target);
}

} // namespace onitaiji
