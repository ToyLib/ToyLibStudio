#pragma once
#include "KitCore/Project/DefinitionPaths.h"

#include "KitGameplay/Spawn/SpawnDifficultyDesc.h"
#include <filesystem>
#include <map>
#include <optional>
#include <string>

namespace toy::kit {

struct SpawnDifficultyDocument
{
    std::string active;
    std::map<std::string, SpawnDifficultyDesc> presets;
    std::optional<std::string> source;
    const SpawnDifficultyDesc& Selected() const;
    void Validate() const;
};

SpawnDifficultyDocument ParseSpawnDifficulty(const std::string& json);
std::string SpawnDifficultyJson(const SpawnDifficultyDocument& document);

// 未導入なら空の文書。不正な設定は呼び出し元で報告する。
SpawnDifficultyDocument LoadSpawnDifficulty(const std::filesystem::path& file);
void SaveSpawnDifficulty(const DefinitionPaths& paths, SpawnDifficultyDocument& document);

} // namespace toy::kit
