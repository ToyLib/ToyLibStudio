#include "KitItem/ItemJson.h"
#include "../KitCore/SourceFile.h"
#include "../JsonKeys.h"
#include <limits>

namespace toy::kit {
using Json = nlohmann::json;

void ItemDesc::Validate() const
{
    if (!DefinitionPaths::ValidId(id) || name.find_first_not_of(" \t\r\n") == std::string::npos || maxStack < 1)
        throw std::invalid_argument("Invalid item ID, name or stack limit: " + id);
    if (use)
    {
        if (use->effects.empty()) throw std::invalid_argument("Missing item effects: " + id);
        for (const auto& effect : use->effects)
            if (effect.type != ItemEffectType::HealHP || effect.amount <= 0)
                throw std::invalid_argument("Invalid item effect: " + id);
    }
    if (!icon.empty())
    {
        const std::filesystem::path path(icon);
        if (!icon.starts_with(DefinitionPaths::Prefix(DefinitionPaths::Textures)) ||
            path.lexically_normal().generic_string() != icon || icon.find_first_of("\\:") != icon.npos ||
            !path.has_filename() || path.filename() == ".." || icon.find('\0') != icon.npos)
            throw std::invalid_argument("Invalid item icon: " + icon);
    }
}

ItemCatalog::ItemCatalog(std::vector<ItemDesc> definitions)
{
    for (auto& item : definitions)
    {
        item.Validate();
        const auto id = item.id;
        if (!items.try_emplace(id, std::move(item)).second)
            throw std::invalid_argument("Duplicate item ID: " + id);
    }
}

const ItemDesc* ItemCatalog::Find(const std::string& id) const
{
    const auto it = items.find(id);
    return it == items.end() ? nullptr : &it->second;
}

ItemDesc ParseItem(const std::string& source)
{
    const auto data = Json::parse(source);
    detail::CheckKeys(data, {"version","id","name","description","icon","category","maxStack","sortOrder","use"});
    if (data.at("version") != 1) throw std::invalid_argument("Unsupported item version");
    auto integer = [](const Json& data, const char* key, int fallback) {
        if (!data.contains(key)) return fallback;
        const auto& value = data.at(key);
        if (!value.is_number_integer() || value.get<double>() < std::numeric_limits<int>::min() ||
            value.get<double>() > std::numeric_limits<int>::max()) throw std::invalid_argument(key);
        return value.get<int>();
    };
    ItemDesc item{data.at("id"), data.at("name"), data.value("description", ""),
                  data.value("icon", ""), data.value("category", ""), integer(data, "maxStack", 99), integer(data, "sortOrder", 0)};
    if (data.contains("use"))
    {
        const auto& spec = data.at("use");
        detail::CheckKeys(spec, {"consume", "effects"});
        auto& use = item.use.emplace();
        use.consume = spec.at("consume").get<bool>();
        if (!spec.at("effects").is_array()) throw std::invalid_argument("Expected effect array");
        for (const auto& effect : spec.at("effects"))
        {
            detail::CheckKeys(effect, {"type", "amount"});
            if (effect.at("type") != "HealHP") throw std::invalid_argument("Unknown item effect");
            use.effects.push_back({ItemEffectType::HealHP, integer(effect, "amount", 0)});
        }
    }
    item.Validate();
    return item;
}

std::string ItemJson(const ItemDesc& item)
{
    item.Validate();
    Json data{{"version",1},{"id",item.id},{"name",item.name},{"description",item.description},
                {"icon",item.icon},{"category",item.category},{"maxStack",item.maxStack},
                {"sortOrder",item.sortOrder}};
    if (item.use)
    {
        auto effects = Json::array();
        for (const auto& effect : item.use->effects)
            effects.push_back({{"type","HealHP"},{"amount",effect.amount}});
        data["use"] = {{"consume",item.use->consume},{"effects",std::move(effects)}};
    }
    return data.dump(2) + "\n";
}

ItemDesc ReadItem(const DefinitionPaths& paths, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id)) throw std::invalid_argument("Invalid item ID: " + id);
    const auto file = paths.JsonSource(DefinitionPaths::Items, DefinitionPaths::Folder(DefinitionPaths::Items) / DefinitionPaths::JsonFile(id));
    auto item = ParseItem(detail::ReadSourceFile(file));
    if (item.id != id) throw std::invalid_argument("Item ID mismatch: " + id);
    if (!item.icon.empty() && !std::filesystem::is_regular_file(paths.RequireDefinitionFile(item.icon)))
        throw std::runtime_error("Missing item icon: " + item.icon);
    return item;
}

std::vector<std::string> ItemIds(const DefinitionPaths& paths)
{
    std::vector<std::string> ids;
    for (const auto& logical : paths.Files(DefinitionPaths::Items, {".json"}))
    {
        const std::filesystem::path path(logical);
        if (path.parent_path() == DefinitionPaths::Folder(DefinitionPaths::Items) &&
            DefinitionPaths::ValidId(path.stem().string())) ids.push_back(path.stem().string());
    }
    return ids;
}

ItemCatalog LoadItemCatalog(const DefinitionPaths& paths)
{
    std::vector<ItemDesc> items;
    for (const auto& id : ItemIds(paths)) items.push_back(ReadItem(paths, id));
    return ItemCatalog(std::move(items));
}
} // namespace toy::kit
