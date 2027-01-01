#pragma once

#include "KitScenario/Phase/PhaseDesc.h"
#include <filesystem>
#include <optional>

namespace toy::kit {

// Phases.json の全遷移先を検査してから返す。
std::string PhasesJson(const PhaseDesc& document);
PhaseDesc ParsePhases(const std::string& json);
// ファイル未配置時だけ nullopt。編集時は解析に使った原文も返す。
std::optional<PhaseDesc> LoadPhases(const std::filesystem::path& file, std::optional<std::string>* source = nullptr);
PhaseDesc ReadPhases(const std::filesystem::path& file);

} // namespace toy::kit
