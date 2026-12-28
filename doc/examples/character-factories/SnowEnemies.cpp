#include "SnowEnemies.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitCharacter/Definition/CharacterCatalog.h"

namespace onitaiji {

toy::kit::character::EnemyFactory MakeDinoFactory(const toy::AssetManager& assets)
{
    using namespace toy::kit;
    const auto data = character::ReadCharacterAsset(DefinitionPaths(assets), DefinitionPaths::Character("Dino"));
    auto resolver = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), data);
    return character::MakeEnemyFactory(ResolveCharacterTemplate(std::move(resolver), data));
}

toy::kit::character::EnemyFactory MakeOrcFactory(const toy::AssetManager& assets)
{
    using namespace toy::kit;
    const auto data = character::ReadCharacterAsset(DefinitionPaths(assets), DefinitionPaths::Character("Orc"));
    auto resolver = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), data);
    return character::MakeEnemyFactory(ResolveCharacterTemplate(std::move(resolver), data));
}

} // namespace onitaiji
