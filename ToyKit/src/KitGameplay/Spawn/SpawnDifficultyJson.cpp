#include "../../KitStudio/Document/JsonDocument.h"
#include "KitGameplay/Spawn/SpawnDifficultyJson.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "Utils/JsonHelper.h"
#include <fstream>

namespace toy::kit {

const SpawnDifficultyDesc& SpawnDifficultyDocument::Selected() const
{
    auto it = presets.find(active);
    if (it == presets.end())
    {
        throw std::invalid_argument("Unknown difficulty: " + active);
    }
    return it->second;
}

void SpawnDifficultyDocument::Validate() const
{
    Selected();
    for (const auto& [id, preset] : presets)
    {
        if (id == "active" || !DefinitionPaths::ValidId(id))
        {
            throw std::invalid_argument("Invalid difficulty preset: " + id);
        }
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
        if (id == "active")
        {
            continue;
        }
        if (!preset.is_object() || preset.size() != 2 || !preset.contains("spawnPointRatio") ||
            !preset.contains("respawnTimeScale") || !preset.at("spawnPointRatio").is_number() ||
            !preset.at("respawnTimeScale").is_number())
        {
            throw std::invalid_argument("Invalid difficulty preset: " + id);
        }
        doc.presets.emplace(id, SpawnDifficultyDesc{preset.at("spawnPointRatio").get<double>(),
                                                    preset.at("respawnTimeScale").get<float>()});
    }
    doc.Validate();
    return doc;
}

SpawnDifficultyDocument LoadSpawnDifficulty(const std::filesystem::path& file)
{
    if (!std::filesystem::exists(file))
    {
        return {};
    }
    std::ifstream input(file, std::ios::binary);
    if (!input)
    {
        throw std::runtime_error("Cannot read Difficulty.json");
    }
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
    {
        root[id] = {{"spawnPointRatio", preset.spawnPointRatio}, {"respawnTimeScale", preset.respawnTimeScale}};
    }
    return root.dump(2) + "\n";
}

void SaveSpawnDifficulty(const DefinitionPaths& paths, SpawnDifficultyDocument& doc)
{
    const auto file = paths.RequireDefinitionFile(DefinitionPaths::Difficulty());
    SaveJsonDocument(file, doc.source, SpawnDifficultyJson(doc), true);
}

} // namespace toy::kit
