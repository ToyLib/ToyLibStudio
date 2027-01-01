#pragma once
#include "KitCore/Project/DefinitionPaths.h"

#include "KitCharacter/Behavior/StateGraph.h"
#include <filesystem>

namespace toy::kit::runtime {

StateGraph ParseDefinition(const std::string& json, const std::string& expectedId);
StateGraph ReadDefinition(const std::filesystem::path& file);
std::string BehaviorOverrides(const StateGraph& original, const StateGraph& edited);
StateGraph ApplyOverrides(const StateGraph& original, const std::filesystem::path& file);
std::string DefinitionJson(const StateGraph& definition);
void WriteDefinition(const DefinitionPaths& paths, const StateGraph& definition, const StateGraph* original = nullptr);

} // namespace toy::kit::runtime
