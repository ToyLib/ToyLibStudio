#include "KitUI/MenuJson.h"
#include "KitEvent/EventDesc.h"
#include "../KitCore/SourceFile.h"
#include "../JsonKeys.h"
#include <array>
#include <set>

namespace toy::kit {
bool MenuDesc::ValidSource() const
{
    if (!dynamic) return ValidMenuItems(items);
    return items.empty() && allowCancel && DefinitionPaths::ValidId(dynamic->provider) &&
           dynamic->visibleRows >= 1 && dynamic->visibleRows <= 16 &&
           ((dynamic->layout == MenuLayout::ChoiceList && !dynamic->refreshOnSelect &&
             !dynamic->showStatus && !dynamic->showDisabledReason &&
             dynamic->question.empty() && dynamic->actionLabel.empty()) ||
            (dynamic->layout == MenuLayout::DetailList && width >= 360 && itemHeight >= 28));
}

namespace {
using Json = nlohmann::json;
constexpr std::array actions{"EmitEvent", "OpenMenu", "Close", "CloseAll"};

void Validate(const MenuDesc& menu)
{
    if (!DefinitionPaths::ValidId(menu.id) || !menu.ValidSource() ||
        !(menu.width >= 64 && menu.width <= 4096 && menu.itemHeight >= 16 && menu.itemHeight <= 256))
        throw std::invalid_argument("Invalid menu ID, items or size: " + menu.id);
    bool canExit = menu.allowCancel;
    for (const auto& item : menu.items)
    {
        if ((item.action == MenuActionType::OpenMenu && !DefinitionPaths::ValidId(item.target)) ||
            (item.action == MenuActionType::EmitEvent && !EventDesc::ValidName(item.target)))
            throw std::invalid_argument("Invalid menu target: " + item.target);
        if (item.action == MenuActionType::Close || item.action == MenuActionType::CloseAll ||
            (item.action == MenuActionType::EmitEvent && item.closeMenu)) canExit = true;
    }
    if (!canExit) throw std::invalid_argument("Menu needs a way to exit: " + menu.id);
}
}

MenuDesc ParseMenu(const std::string& source)
{
    const auto data = Json::parse(source);
    detail::CheckKeys(data, {"version","id","title","pauseGame","allowCancel","width","itemHeight","items","dynamic"});
    if (data.at("version") != 1 || data.contains("items") == data.contains("dynamic"))
        throw std::invalid_argument("Invalid menu version or items");
    MenuDesc menu;
    menu.id = data.at("id");
    menu.title = data.value("title", "");
    menu.pauseGame = data.value("pauseGame", false);
    menu.allowCancel = data.value("allowCancel", true);
    menu.width = data.value("width", menu.width);
    menu.itemHeight = data.value("itemHeight", menu.itemHeight);
    if (data.contains("dynamic"))
    {
        const auto& spec = data.at("dynamic");
        detail::CheckKeys(spec, {"provider","layout","visibleRows","emptyText","showIcon","showValue","showDescription","showStatus","showDisabledReason","refreshOnSelect","actionLabel","question"});
        auto& dynamic = menu.dynamic.emplace();
        dynamic.provider = spec.at("provider");
        const auto layout = spec.at("layout").get<std::string>();
        if (layout == "ChoiceList") dynamic.layout = MenuLayout::ChoiceList;
        else if (layout != "DetailList") throw std::invalid_argument("Invalid dynamic menu layout");
        if (spec.contains("visibleRows") && (!spec.at("visibleRows").is_number_integer() ||
            spec.at("visibleRows") < 1 || spec.at("visibleRows") > 16))
            throw std::invalid_argument("Invalid number of menu rows");
        dynamic.visibleRows = spec.value("visibleRows", 6);
        dynamic.emptyText = spec.value("emptyText", "");
        dynamic.showIcon = spec.value("showIcon", true);
        dynamic.showValue = spec.value("showValue", true);
        dynamic.showStatus = spec.value("showStatus", false);
        dynamic.showDisabledReason = spec.value("showDisabledReason", false);
        dynamic.refreshOnSelect = spec.value("refreshOnSelect", false);
        dynamic.actionLabel = spec.value("actionLabel", "");
        dynamic.question = spec.value("question", "");
        dynamic.showDescription = spec.value("showDescription", true);
        Validate(menu);
        return menu;
    }
    if (!data.at("items").is_array()) throw std::invalid_argument("Expected menu items");
    for (const auto& row : data.at("items"))
    {
        detail::CheckKeys(row, {"label","action","target","question","closeMenu"});
        const auto name = row.at("action").get<std::string>();
        const auto it = std::ranges::find(actions, name);
        if (it == actions.end()) throw std::invalid_argument("Unknown menu action: " + name);
        menu.items.push_back({row.at("label"), row.value("target", ""), row.value("closeMenu", true),
                              static_cast<MenuActionType>(it - actions.begin()), row.value("question", "")});
    }
    Validate(menu);
    return menu;
}

std::string MenuJson(const MenuDesc& menu)
{
    Validate(menu);
    Json data{{"version",1},{"id",menu.id},{"title",menu.title},{"pauseGame",menu.pauseGame},
              {"allowCancel",menu.allowCancel},{"width",menu.width},{"itemHeight",menu.itemHeight}};
    if (menu.dynamic)
    {
        const auto& d = *menu.dynamic;
        data["dynamic"] = {{"provider",d.provider},{"layout",d.layout == MenuLayout::DetailList ? "DetailList" : "ChoiceList"},
                           {"visibleRows",d.visibleRows},{"emptyText",d.emptyText},{"showIcon",d.showIcon},
                           {"showValue",d.showValue},{"showDescription",d.showDescription},
                           {"showStatus",d.showStatus},{"showDisabledReason",d.showDisabledReason},
                           {"refreshOnSelect",d.refreshOnSelect},{"actionLabel",d.actionLabel},{"question",d.question}};
    }
    for (const auto& item : menu.items)
    {
        Json row{{"label",item.label},{"action",actions.at(static_cast<size_t>(item.action))}};
        if (!item.target.empty()) row["target"] = item.target;
        if (!item.question.empty()) row["question"] = item.question;
        if (!item.closeMenu) row["closeMenu"] = false;
        data["items"].push_back(std::move(row));
    }
    return data.dump(2) + "\n";
}

MenuDesc ReadMenu(const DefinitionPaths& paths, const std::string& id)
{
    if (!DefinitionPaths::ValidId(id)) throw std::invalid_argument("Invalid menu ID: " + id);
    const auto file = paths.JsonSource(DefinitionPaths::Menus, DefinitionPaths::Folder(DefinitionPaths::Menus) / DefinitionPaths::JsonFile(id));
    auto menu = ParseMenu(detail::ReadSourceFile(file));
    if (menu.id != id) throw std::invalid_argument("Menu ID mismatch: " + id);
    return menu;
}

std::vector<std::string> MenuIds(const DefinitionPaths& paths)
{
    std::vector<std::string> result;
    for (const auto& logical : paths.Files(DefinitionPaths::Menus, {".json"}))
    {
        const std::filesystem::path path(logical);
        if (path.parent_path() == DefinitionPaths::Folder(DefinitionPaths::Menus) &&
            DefinitionPaths::ValidId(path.stem().string())) result.push_back(path.stem().string());
    }
    std::ranges::sort(result);
    return result;
}

MenuTree ResolveMenus(const DefinitionPaths& paths, const MenuDesc& root)
{
    Validate(root);
    MenuTree result;
    std::set<std::string> visiting;
    auto visit = [&](auto&& self, const MenuDesc& menu) -> void {
        if (!visiting.insert(menu.id).second) throw std::invalid_argument("Menu cycle: " + menu.id);
        for (const auto& item : menu.items)
            if (item.action == MenuActionType::OpenMenu && !result.contains(item.target))
            {
                if (visiting.contains(item.target)) throw std::invalid_argument("Menu cycle: " + item.target);
                self(self, ReadMenu(paths, item.target));
            }
        visiting.erase(menu.id);
        result.emplace(menu.id, menu);
    };
    visit(visit, root);
    return result;
}
} // namespace toy::kit
