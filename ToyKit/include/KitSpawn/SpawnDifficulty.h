#pragma once
#include "KitSpawn/Spawner.h"
#include <filesystem>
#include <map>

namespace toy::kit {

struct SpawnDifficultyDesc
{
    double spawnPointRatio = 1.0;
    float respawnTimeScale = 1.f;
    bool operator==(const SpawnDifficultyDesc&) const = default;
    void Validate() const;
    void Apply(SpawnerDesc& spawner) const;
};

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
void SaveSpawnDifficulty(const std::filesystem::path& file, SpawnDifficultyDocument& document);

} // namespace toy::kit
