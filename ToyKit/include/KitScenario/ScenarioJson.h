#pragma once

#include "KitScenario/ScenarioDocument.h"
#include <filesystem>

namespace toy::kit {

ScenarioDocument ParseScenarioDocument(const std::string& json);
std::string ScenarioJson(const ScenarioDocument& document);
ScenarioDesc ParseScenario(const std::string& json);
ScenarioDesc LoadScenario(const std::filesystem::path& file);

} // namespace toy::kit
