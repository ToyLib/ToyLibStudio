#pragma once

#include "KitPhase/PhaseDesc.h"
#include <filesystem>

namespace toy::kit {

// Phases.json の全遷移先を検査してから返す。
std::string PhasesJson(const PhaseDesc& document);
PhaseDesc ParsePhases(const std::string& json);
PhaseDesc ReadPhases(const std::filesystem::path& file);

} // namespace toy::kit
