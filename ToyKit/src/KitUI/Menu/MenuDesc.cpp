#include "KitUI/Menu/MenuJson.h"
#include "KitEvent/EventRegistry.h"
#include <algorithm>

namespace toy::kit {
bool MenuDesc::ValidSource() const
{
    if (!dynamic)
    {
        return ValidMenuItems(items);
    }
    return items.empty() && allowCancel && DefinitionPaths::ValidId(dynamic->provider) &&
           dynamic->visibleRows >= 1 && dynamic->visibleRows <= 16 &&
           ((dynamic->layout == MenuLayout::ChoiceList && !dynamic->refreshOnSelect &&
             !dynamic->showStatus && !dynamic->showDisabledReason &&
             dynamic->question.empty() && dynamic->actionLabel.empty()) ||
            (dynamic->layout == MenuLayout::DetailList && width >= 360 && itemHeight >= 28));
}

void MenuDesc::Validate() const
{
    const auto& menu = *this;
    if (!DefinitionPaths::ValidId(menu.id) || !menu.ValidSource() ||
        !(menu.width >= 64 && menu.width <= 4096 && menu.itemHeight >= 16 && menu.itemHeight <= 256))
    {
        throw std::invalid_argument("Invalid menu ID, items or size: " + menu.id);
    }
    bool canExit = menu.allowCancel;
    for (const auto& item : menu.items)
    {
        if ((item.action == MenuActionType::OpenMenu && !DefinitionPaths::ValidId(item.target)) ||
            (item.action == MenuActionType::EmitEvent && !EventDesc::ValidName(item.target)))
        {
            throw std::invalid_argument("Invalid menu target: " + item.target);
        }
        if (item.action == MenuActionType::Close || item.action == MenuActionType::CloseAll ||
            (item.action == MenuActionType::EmitEvent && item.closeMenu))
        {
            canExit = true;
        }
    }
    if (!canExit)
    {
        throw std::invalid_argument("Menu needs a way to exit: " + menu.id);
    }
}

void ValidateMenuTree(const MenuTree& tree, const EventRegistry& events, const std::vector<std::string>* providers)
{
    for (const auto& [id, menu] : tree)
    {
        if (providers && menu.dynamic && std::find(providers->begin(), providers->end(), menu.dynamic->provider) == providers->end())
        {
            throw std::invalid_argument("Missing menu provider: " + menu.dynamic->provider);
        }
        for (const auto& item : menu.items)
        {
            if (item.action != MenuActionType::EmitEvent)
            {
                continue;
            }
            const auto* event = events.Find(item.target);
            if (!event || (event->defaultScope != EventScope::Scene && event->defaultScope != EventScope::Game))
            {
                throw std::invalid_argument("Invalid menu event: " + item.target);
            }
            event->ValidatePayload({});
        }
    }
}
}
