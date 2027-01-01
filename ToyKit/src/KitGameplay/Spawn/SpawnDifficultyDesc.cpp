#include "KitGameplay/Spawn/SpawnDifficultyDesc.h"
#include "KitGameplay/Spawn/Spawner.h"
#include <cmath>
#include <stdexcept>

namespace toy::kit {

void SpawnDifficultyDesc::Validate() const
{
    if (!std::isfinite(spawnPointRatio) || spawnPointRatio < 0 || spawnPointRatio > 1)
    {
        throw std::invalid_argument("spawnPointRatio must be in [0,1]");
    }
    if (!std::isfinite(respawnTimeScale) || respawnTimeScale <= 0)
    {
        throw std::invalid_argument("respawnTimeScale must be positive");
    }
}

// 元の並びの先頭から出現地点を残し、再出現までの時間に倍率を掛ける。
void SpawnDifficultyDesc::Apply(toy::kit::SpawnerDesc& spawner) const
{
    Validate();
    // JSON の並び順を出現の優先順位とする。難易度を上げても既存の地点は残る。
    // 端数は切り上げる。地点があれば正の比率で最低 1 地点、0 なら出現なし。
    const auto count = static_cast<size_t>(std::ceil(spawner.points.size() * spawnPointRatio));
    // 個数保証のある抽選群は全候補を保持する。
    if (!spawner.sampleCount)
    {
        spawner.points.resize(count);
    }

    // 地点別の指定があるときも倍率は一度だけ掛ける。
    spawner.respawnDelaySec *= respawnTimeScale;
    for (auto& point : spawner.points)
    {
        if (point.respawnDelaySec)
        {
            *point.respawnDelaySec *= respawnTimeScale;
        }
    }
}

} // namespace toy::kit
