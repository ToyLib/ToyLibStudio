#pragma once

namespace toy::kit {

struct SpawnerDesc;

struct SpawnDifficultyDesc
{
    double spawnPointRatio = 1.0;
    float respawnTimeScale = 1.f;
    bool operator==(const SpawnDifficultyDesc&) const = default;
    void Validate() const;
    void Apply(SpawnerDesc& spawner) const;
};

} // namespace toy::kit
