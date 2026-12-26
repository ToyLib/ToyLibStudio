#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitCharacter/CharacterRegistry.h"

namespace toy::kit::runtime {
std::map<std::string, BehaviorDeclaration> ReadBehaviorDeclarations(const DefinitionPaths& paths);
bool ReadBehaviorCatalog(CharacterRegistry& registry, const DefinitionPaths& paths,
                         const std::filesystem::path& file, bool linked);
}
