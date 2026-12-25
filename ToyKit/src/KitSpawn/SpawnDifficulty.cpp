#include "KitStudio/JsonDocument.h"
#include "KitSpawn/SpawnDifficulty.h"
#include "KitStudio/GearPaths.h"
#include "Utils/JsonHelper.h"
#include <fstream>

namespace toy::kit {

namespace {
using Json = nlohmann::json;

SpawnDifficultyDocument Decode(const Json& root)
{
    SpawnDifficultyDocument doc;
    doc.active = root.at("active").get<std::string>();
    for (const auto& [id, preset] : root.items())
    {
        if (id == "active") continue;
        if (!GearPaths::ValidId(id) || !preset.is_object() || preset.size() != 2)
            throw std::invalid_argument("Invalid difficulty preset: " + id);
        const auto& ratio = preset.at("spawnPointRatio");
        const auto& scale = preset.at("respawnTimeScale");
        if (!ratio.is_number() || ratio < 0 || ratio > 1)
            throw std::invalid_argument(id + ": spawnPointRatio must be in [0,1]");
        if (!scale.is_number() || !std::isfinite(scale.get<float>()) || scale.get<float>() <= 0)
            throw std::invalid_argument(id + ": respawnTimeScale must be positive");
        doc.presets.emplace(id, SpawnDifficulty{ratio.get<double>(), scale.get<float>()});
    }
    if (!doc.presets.contains(doc.active)) throw std::invalid_argument("Unknown difficulty: " + doc.active);
    return doc;
}
} // namespace

SpawnDifficultyDocument LoadSpawnDifficulty(const std::filesystem::path& file)
{
    if (!std::filesystem::exists(file)) return {};
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read Difficulty.json");
    std::string text(std::istreambuf_iterator<char>(input), {});
    auto doc = Decode(Json::parse(text));
    doc.source = std::move(text);
    return doc;
}

void SaveSpawnDifficulty(const std::filesystem::path& file, SpawnDifficultyDocument& doc)
{
    Json root = {{"active", doc.active}};
    for (const auto& [id, preset] : doc.presets)
        root[id] = {{"spawnPointRatio", preset.spawnPointRatio}, {"respawnTimeScale", preset.respawnTimeScale}};
    Decode(root);
    SaveJsonDocument(file, doc.source, root.dump(2) + "\n", true);
}

// 元の並びの先頭から出現地点を残し、再出現までの時間に倍率を掛ける。
void SpawnDifficulty::Apply(toy::kit::SpawnerDesc& spawner) const
{
    // JSON の並び順を出現の優先順位とする。難易度を上げても既存の地点は残る。
    // 端数は切り上げる。地点があれば正の比率で最低 1 地点、0 なら出現なし。
    const auto count = static_cast<size_t>(std::ceil(spawner.points.size() * std::clamp(spawnPointRatio, 0.0, 1.0)));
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

} // namespace toy::kit
