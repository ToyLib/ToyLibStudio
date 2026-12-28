#include "FieldEnemies.h"
#include "KitCharacter/Asset/CharacterAsset.h"
#include "KitCharacter/Definition/CharacterCatalog.h"

namespace onitaiji {

toy::kit::character::EnemyFactory MakeCactoroFactory(const toy::AssetManager& assets)
{
    using namespace toy::kit;
    const auto data = character::ReadCharacterAsset(DefinitionPaths(assets), DefinitionPaths::Character("Cactoro"));
    auto resolver = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), data);
    return character::MakeEnemyFactory(ResolveCharacterTemplate(std::move(resolver), data));
}

toy::kit::character::EnemyFactory MakeBunnyFactory(const toy::AssetManager& assets)
{
    using namespace toy::kit;
    const auto data = character::ReadCharacterAsset(DefinitionPaths(assets), DefinitionPaths::Character("Bunny"));
    auto resolver = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), data);
    return character::MakeEnemyFactory(ResolveCharacterTemplate(std::move(resolver), data));
}

} // namespace onitaiji
