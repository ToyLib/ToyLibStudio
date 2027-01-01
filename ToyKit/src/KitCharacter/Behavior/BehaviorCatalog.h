#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitCharacter/Module/CharacterRegistry.h"

namespace toy::kit::runtime {
std::map<std::string, BehaviorDeclaration> ReadBehaviorDeclarations(const DefinitionPaths& paths);
enum class CatalogResult { Missing, Verified, Stale, Imported };
CatalogResult ReadBehaviorCatalog(CharacterRegistry& registry, const DefinitionPaths& paths,
                         const std::filesystem::path& file, bool linked);
}
