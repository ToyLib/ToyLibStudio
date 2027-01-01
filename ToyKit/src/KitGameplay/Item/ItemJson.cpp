#include "KitCore/Application/Icon.h"
#include "KitGameplay/Item/ItemJson.h"
#include "../../KitCore/Project/SourceFile.h"
#include "../GameplayEffectJson.h"
#include <limits>

namespace toy::kit {
using Json = nlohmann::json;

ItemDesc ParseItem(const std::string& source)
{
    const auto data = Json::parse(source);
    detail::CheckKeys(data, {"version","id","name","description","icon","category","maxStack","sortOrder","use"});
    if (data.at("version") != 1)
    {
        throw std::invalid_argument("Unsupported item version");
    }
    auto integer = [](const Json& data, const char* key, int fallback) {
        if (!data.contains(key))
        {
            return fallback;
        }
        const auto& value = data.at(key);
        if (!value.is_number_integer() || value.get<double>() < std::numeric_limits<int>::min() ||
            value.get<double>() > std::numeric_limits<int>::max())
        {
            throw std::invalid_argument(key);
        }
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
        use.effects = detail::ReadEffects(spec.at("effects"));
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
        data["use"] = {{"consume",item.use->consume},{"effects",detail::WriteEffects(item.use->effects)}};
    }
    return data.dump(2) + "\n";
}

ItemDesc ReadItem(const DefinitionPaths& paths, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid item ID: " + id);
    }
    const auto file = paths.JsonSource(DefinitionPaths::Items, DefinitionPaths::Folder(DefinitionPaths::Items) / DefinitionPaths::JsonFile(id));
    auto item = ParseItem(detail::ReadSourceFile(file));
    if (item.id != id)
    {
        throw std::invalid_argument("Item ID mismatch: " + id);
    }
    RequireIcon(paths, item.icon);
    return item;
}

std::vector<std::string> ItemIds(const DefinitionPaths& paths)
{
    std::vector<std::string> ids;
    for (const auto& logical : paths.Files(DefinitionPaths::Items, {".json"}))
    {
        const std::filesystem::path path(logical);
        if (path.parent_path() == DefinitionPaths::Folder(DefinitionPaths::Items) &&
            DefinitionPaths::ValidId(path.stem().string()))
        {
            ids.push_back(path.stem().string());
        }
    }
    return ids;
}

ItemCatalog LoadItemCatalog(const DefinitionPaths& paths)
{
    std::vector<ItemDesc> items;
    for (const auto& id : ItemIds(paths))
    {
        items.push_back(ReadItem(paths, id));
    }
    return ItemCatalog(std::move(items));
}
} // namespace toy::kit
