#pragma once

#include "KitScenario/ScenarioDocument.h"
#include <filesystem>
#include <map>
#include <optional>
#include <vector>

namespace toy::kit {

class DefinitionPaths;

struct ScenarioEntry
{
    std::filesystem::path file;
    std::string id, error;
};

// 編集・検証用。重複や不正な台本は files にだけ残す。
struct ResolvedScenarios
{
    std::vector<ScenarioEntry> files;
    std::map<std::string, ScenarioDesc> definitions;
};

ResolvedScenarios ReadScenarios(const DefinitionPaths& paths);
ScenarioDocument ReadScenarioDocument(const std::filesystem::path& file, std::optional<std::string>& source);
ScenarioDocument ParseScenarioDocument(const std::string& json);
std::string ScenarioJson(const ScenarioDocument& document);
ScenarioDesc ParseScenario(const std::string& json);
ScenarioDesc LoadScenario(const std::filesystem::path& file);

} // namespace toy::kit
