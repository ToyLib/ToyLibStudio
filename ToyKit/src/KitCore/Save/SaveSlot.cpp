#include "KitCore/Save/SaveSlot.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "../../JsonDocument.h"
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

namespace toy::kit
{
using Json = nlohmann::json;

std::filesystem::path SaveDirectory(const std::string& game)
{
    if (!DefinitionPaths::ValidId(game))
    {
        throw std::invalid_argument("Invalid save directory");
    }
    std::unique_ptr<char, decltype(&SDL_free)> folder(SDL_GetPrefPath("ToyLib", game.c_str()), SDL_free);
    if (!folder)
    {
        throw std::runtime_error("Cannot locate save directory");
    }
    return std::filesystem::u8path(folder.get());
}

static Json Encode(const SaveData& data)
{
    const auto& progress = data.progress;
    if (progress.scene.empty() || progress.flags.contains(""))
    {
        throw std::invalid_argument("Invalid progress");
    }
    Json items = Json::object();
    for (const auto& item : data.items)
    {
        if (item.itemId.empty() || item.count <= 0 || items.contains(item.itemId))
        {
            throw std::invalid_argument("Invalid save item");
        }
        items[item.itemId] = item.count;
    }
    return {{"version", 1}, {"scene", progress.scene}, {"milestone", progress.milestone},
            {"flags", progress.flags}, {"items", items}};
}

void WriteSave(const std::filesystem::path& file, const SaveData& data)
{
    const auto json = Encode(data);
    if (!detail::SaveJson(file, json, !std::filesystem::exists(file), []()
        {
            return true;
        }))
    {
        throw std::runtime_error("Cannot write save slot");
    }
}

SaveData ReadSave(const std::filesystem::path& file)
{
    std::ifstream input(file);
    const auto json = Json::parse(input);
    SaveData data;
    auto& progress = data.progress;
    json.at("scene").get_to(progress.scene);
    json.at("milestone").get_to(progress.milestone);
    json.at("flags").get_to(progress.flags);
    for (const auto& [id, count] : json.at("items").items())
    {
        if (!count.is_number_integer() || count <= 0 || count > std::numeric_limits<int>::max())
        {
            throw std::invalid_argument("Invalid save count");
        }
        data.items.push_back({id, count.get<int>()});
    }
    if (!detail::SameJson(Encode(data), json))
    {
        throw std::invalid_argument("Unsupported save format");
    }
    return data;
}

bool RestoreItems(const SaveData& data, Inventory& bag)
{
    auto next = bag;
    next.Clear();
    for (const auto& item : data.items)
    {
        if (!next.Add(item.itemId, item.count))
        {
            return false;
        }
    }
    bag = std::move(next);
    return true;
}
}
