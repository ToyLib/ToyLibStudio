#include "KitCore/Application/Icon.h"
#include "KitGameplay/Item/ItemDocument.h"
#include "KitWorld/Object/ObjectJson.h"
#include "../../KitCore/Project/SourceFile.h"
#include "../../JsonDocument.h"

namespace toy::kit {
std::filesystem::path ItemDocument::Destination(const std::string& id) const
{
    if (!DefinitionPaths::ValidId(id))
    {
        throw std::invalid_argument("Invalid item ID: " + id);
    }
    return paths.JsonSource(DefinitionPaths::Items, DefinitionPaths::Folder(DefinitionPaths::Items) / DefinitionPaths::JsonFile(id));
}

std::filesystem::path ItemDocument::Logical() const
{
    if (IsNew())
    {
        return {};
    }
    return DefinitionPaths::Folder(DefinitionPaths::Items) / DefinitionPaths::JsonFile(baseline.id);
}

void ItemDocument::Open(const std::string& id)
{
    auto text = detail::ReadSourceFile(Destination(id));
    auto item = ParseItem(text);
    if (item.id != id)
    {
        throw std::invalid_argument("Item ID mismatch: " + id);
    }
    baseline = std::move(item);
    source = std::move(text);
}

std::vector<std::string> ItemDocument::Icons() const
{
    return paths.Files(DefinitionPaths::Textures, {".png", ".jpg", ".jpeg", ".bmp"});
}

std::vector<std::string> ItemDocument::References() const
{
    std::vector<std::string> result;
    if (IsNew())
    {
        return result;
    }
    for (const auto& logical : paths.Files(DefinitionPaths::Objects, {".json"}))
    {
        auto object = ReadObject(paths.JsonSource(DefinitionPaths::Objects, logical));
        if (object.interaction && object.interaction->itemId == baseline.id)
        {
            result.push_back(logical);
        }
    }
    return result;
}

bool ItemDocument::ChangedOnDisk() const
{
    if (IsNew())
    {
        return false;
    }
    const auto file = Destination(baseline.id);
    return !std::filesystem::exists(file) || detail::ReadSourceFile(file) != source;
}

void ItemDocument::Save(const ItemDesc& draft)
{
    if (!IsNew() && draft.id != baseline.id)
    {
        throw std::invalid_argument("Item ID changed");
    }
    auto next = draft;
    auto text = ItemJson(next);
    RequireIcon(paths, next.icon);
    if (ParseItem(text) != next)
    {
        throw std::runtime_error("Item round trip failed");
    }
    if (!detail::SaveJsonFromText(Destination(next.id), nlohmann::json::parse(text), source))
    {
        throw std::runtime_error("Cannot save item. Check for external changes and reload.");
    }
    source = std::move(text);
    baseline = std::move(next);
}

void ItemDocument::Delete()
{
    if (IsNew())
    {
        throw std::runtime_error("No saved item");
    }
    const auto refs = References();
    if (!refs.empty())
    {
        throw std::runtime_error("Referenced by: " + refs.front());
    }
    if (ChangedOnDisk() || !std::filesystem::remove(Destination(baseline.id)))
    {
        throw std::runtime_error("Cannot delete item. Check for external changes and reload.");
    }
    source.clear();
    baseline = {};
}
} // namespace toy::kit
