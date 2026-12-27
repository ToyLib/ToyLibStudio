#include "KitStudio/MenuDocument.h"
#include "KitCore/ProjectDefaultsJson.h"
#include "KitEvent/EventDocument.h"
#include "KitUI/HUD/HudJson.h"
#include "../KitCore/SourceFile.h"
#include "../JsonDocument.h"

namespace toy::kit {
namespace {
auto File(const DefinitionPaths& paths, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id)) throw std::invalid_argument("Invalid menu ID: " + id);
    return paths.JsonSource(DefinitionPaths::Menus, DefinitionPaths::Folder(DefinitionPaths::Menus) / DefinitionPaths::JsonFile(id));
}
}

void MenuDocument::Open(const std::string& id)
{
    auto text = detail::ReadSourceFile(File(paths, id));
    auto menu = ParseMenu(text);
    if (menu.id != id) throw std::invalid_argument("Menu ID mismatch: " + id);
    baseline = std::move(menu);
    source = std::move(text);
}

void MenuDocument::Create(const std::string& id)
{
    if (std::filesystem::exists(File(paths, id))) throw std::invalid_argument("Menu already exists: " + id);
    baseline = MenuDesc{.id = id};
    source.clear();
}

bool MenuDocument::ChangedOnDisk() const
{
    const auto file = File(paths, baseline.id);
    if (!std::filesystem::exists(file)) return !IsNew();
    return IsNew() || detail::ReadSourceFile(file) != source;
}

std::vector<std::string> MenuDocument::EventNames() const
{
    const auto events = ProjectEvents(paths);
    std::vector<std::string> names;
    for (const auto& [name, desc] : events.Definitions())
    {
        if ((desc.defaultScope == EventScope::Scene || desc.defaultScope == EventScope::Game) &&
            !std::ranges::any_of(desc.fields, &EventFieldDesc::required)) names.push_back(name);
    }
    std::ranges::sort(names);
    return names;
}

MenuTree MenuDocument::Preview(const MenuDesc& draft) const
{
    auto tree = ResolveMenus(paths, draft);
    const auto events = ProjectEvents(paths);
    for (const auto& [id, menu] : tree)
        for (const auto& item : menu.items)
        {
            if (item.action != MenuActionType::EmitEvent) continue;
            const auto* event = events.Find(item.target);
            if (!event || (event->defaultScope != EventScope::Scene && event->defaultScope != EventScope::Game))
                throw std::invalid_argument("Invalid menu event: " + item.target);
            event->ValidatePayload({});
        }
    return tree;
}

void MenuDocument::Save(const MenuDesc& draft)
{
    if (draft.id != baseline.id) throw std::invalid_argument("Menu ID changed");
    Preview(draft);
    auto next = draft;
    auto text = MenuJson(next);
    if (ParseMenu(text) != draft) throw std::runtime_error("Menu round trip failed");
    // 共通 API は新規を排他作成し、更新は元ファイルの退避と一時ファイルの置換で行う。
    if (!detail::SaveJsonFromText(File(paths, draft.id), nlohmann::json::parse(text), source))
        throw std::runtime_error("Cannot save menu. Check for external changes and reload.");
    baseline = std::move(next);
    source = std::move(text);
}

void MenuDocument::Delete()
{
    const auto& id = baseline.id;
    if (IsNew()) throw std::runtime_error("No saved menu");
    for (const auto& other : MenuIds(paths))
    {
        if (other == id) continue;
        for (const auto& item : ReadMenu(paths, other).items)
            if (item.action == MenuActionType::OpenMenu && item.target == id)
                throw std::runtime_error("Referenced by menu: " + other);
    }
    auto checkHud = [&](const HudLayoutDesc& hud) {
        if (hud.pauseMenu == id || std::ranges::any_of(hud.slots, [&](const auto& slot) {
                return slot.menu && slot.menu->id == id;
            })) throw std::runtime_error("Referenced by HUD: " + hud.id);
    };
    checkHud(LoadProjectDefaults(paths).hud);
    for (const auto& logical : paths.Files(DefinitionPaths::HUDs, {".json"}))
        checkHud(LoadHudLayout(paths.JsonSource(DefinitionPaths::HUDs, logical)));
    if (ChangedOnDisk() || !std::filesystem::remove(File(paths, id)))
        throw std::runtime_error("Cannot delete menu. Check for external changes and reload.");
    baseline = {};
    source.clear();
}
} // namespace toy::kit
