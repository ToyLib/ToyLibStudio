#pragma once
#include "KitSpawn/Spawner.h"
#include <filesystem>
#include <map>

namespace toy::kit {

struct SpawnDifficulty
{
    double spawnPointRatio = 1.0;
    float respawnTimeScale = 1.f;
    void Apply(SpawnerDesc& spawner) const;
};

struct SpawnDifficultyDocument
{
    std::string active;
    std::map<std::string, SpawnDifficulty> presets;
    std::optional<std::string> source;
};

// 未導入なら空の文書。不正な設定は呼び出し元で報告する。
SpawnDifficultyDocument LoadSpawnDifficulty(const std::filesystem::path& file);
void SaveSpawnDifficulty(const std::filesystem::path& file, SpawnDifficultyDocument& document);

} // namespace toy::kit
