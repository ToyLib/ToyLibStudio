#include "Difficulty.h"
#include "Utils/JsonHelper.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace onitaiji {

// 選択中の難易度を検証し、読み込みに失敗した場合は原因をログに残す。
Difficulty LoadDifficulty(const std::string& path)
{
    nlohmann::json root;
    if (!JsonHelper::LoadFromFile(path, root))
    {
        return {};
    }

    try
    {
        // active で選んだ設定を一組として検証する。片方だけ不正でも両方を既定値に戻す。
        const auto& preset = root.at(root.at("active").get<std::string>());
        const auto& ratio = preset.at("spawnPointRatio");
        const auto& scale = preset.at("respawnTimeScale");
        if (!ratio.is_number() || ratio < 0 || ratio > 1)
        {
            throw std::invalid_argument("spawnPointRatio must be between 0 and 1");
        }
        if (!scale.is_number() || !std::isfinite(scale.get<float>()) || scale.get<float>() <= 0)
        {
            throw std::invalid_argument("respawnTimeScale must be positive");
        }
        return {ratio.get<double>(), scale.get<float>()};
    }
    catch (const std::exception& e)
    {
        std::cerr << "[Difficulty] " << path << ": " << e.what()
                  << " (using unmodified stage settings)\n";
        return {};
    }
}

// 元の並びの先頭から出現地点を残し、再出現までの時間に倍率を掛ける。
void Difficulty::Apply(toy::kit::SpawnerDesc& spawner) const
{
    // JSON の並び順を出現の優先順位とする。難易度を上げても既存の地点は残る。
    // 端数は切り上げる。地点があれば正の比率で最低 1 地点、0 なら出現なし。
    const auto count = static_cast<size_t>(std::ceil(spawner.points.size() * spawnPointRatio));
    spawner.points.resize(count);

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

} // namespace onitaiji
