#include "FieldNPCs.h"
#include "KitCharacter/CharacterAsset.h"
#include "KitCharacter/CharacterCatalog.h"

namespace onitaiji {

toy::kit::character::NPCFactory MakeNorikoFactory(const toy::AssetManager& assets)
{
    using namespace toy::kit;
    const auto data = character::ReadCharacterAsset(DefinitionPaths(assets), DefinitionPaths::Character("Noriko"));
    auto resolver = runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), data);
    return character::MakeNPCFactory(ResolveCharacterTemplate(std::move(resolver), data));
}

} // namespace onitaiji
