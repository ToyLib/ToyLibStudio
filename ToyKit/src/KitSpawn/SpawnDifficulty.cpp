#include "KitStudio/JsonDocument.h"
#include "KitSpawn/SpawnDifficulty.h"
#include "KitCore/DefinitionPaths.h"
#include "Utils/JsonHelper.h"
#include <fstream>

namespace toy::kit {

void SpawnDifficultyDesc::Validate() const
{
    if (!std::isfinite(spawnPointRatio) || spawnPointRatio < 0 || spawnPointRatio > 1)
        throw std::invalid_argument("spawnPointRatio must be in [0,1]");
    if (!std::isfinite(respawnTimeScale) || respawnTimeScale <= 0)
        throw std::invalid_argument("respawnTimeScale must be positive");
}

const SpawnDifficultyDesc& SpawnDifficultyDocument::Selected() const
{
    auto it = presets.find(active);
    if (it == presets.end()) throw std::invalid_argument("Unknown difficulty: " + active);
    return it->second;
}

void SpawnDifficultyDocument::Validate() const
{
    Selected();
    for (const auto& [id, preset] : presets)
    {
        if (id == "active" || !DefinitionPaths::ValidId(id))
            throw std::invalid_argument("Invalid difficulty preset: " + id);
        try { preset.Validate(); }
        catch (const std::invalid_argument& e) { throw std::invalid_argument(id + ": " + e.what()); }
    }
}

SpawnDifficultyDocument ParseSpawnDifficulty(const std::string& json)
{
    const auto root = nlohmann::json::parse(json);
    SpawnDifficultyDocument doc;
    doc.active = root.at("active").get<std::string>();
    for (const auto& [id, preset] : root.items())
    {
        if (id == "active") continue;
        if (!preset.is_object() || preset.size() != 2 || !preset.contains("spawnPointRatio") ||
            !preset.contains("respawnTimeScale") || !preset.at("spawnPointRatio").is_number() ||
            !preset.at("respawnTimeScale").is_number())
            throw std::invalid_argument("Invalid difficulty preset: " + id);
        doc.presets.emplace(id, SpawnDifficultyDesc{preset.at("spawnPointRatio").get<double>(),
                                                    preset.at("respawnTimeScale").get<float>()});
    }
    doc.Validate();
    return doc;
}

SpawnDifficultyDocument LoadSpawnDifficulty(const std::filesystem::path& file)
{
    if (!std::filesystem::exists(file)) return {};
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read Difficulty.json");
    std::string text(std::istreambuf_iterator<char>(input), {});
    auto doc = ParseSpawnDifficulty(text);
    doc.source = std::move(text);
    return doc;
}

std::string SpawnDifficultyJson(const SpawnDifficultyDocument& doc)
{
    doc.Validate();
    nlohmann::json root = {{"active", doc.active}};
    for (const auto& [id, preset] : doc.presets)
        root[id] = {{"spawnPointRatio", preset.spawnPointRatio}, {"respawnTimeScale", preset.respawnTimeScale}};
    return root.dump(2) + "\n";
}

void SaveSpawnDifficulty(const std::filesystem::path& file, SpawnDifficultyDocument& doc)
{
    SaveJsonDocument(file, doc.source, SpawnDifficultyJson(doc), true);
}

// 元の並びの先頭から出現地点を残し、再出現までの時間に倍率を掛ける。
void SpawnDifficultyDesc::Apply(toy::kit::SpawnerDesc& spawner) const
{
    Validate();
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

} // namespace toy::kit
