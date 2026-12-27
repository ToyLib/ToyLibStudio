#include "KitUI/Menu.h"
#include "KitScene/IScene.h"
#include "UI/UIStack.h"
#include <memory>
#include <utility>

namespace toy::kit {

namespace {
// 決定時に ChoiceListActor が閉じるので、親を残す場合は同じ一覧と位置を復元してから通知する。
void ShowPage(ChoiceListActor& screen, std::shared_ptr<const std::vector<MenuAction>> actions, int selected)
{
    std::vector<std::string> labels;
    labels.reserve(actions->size());
    for (const auto& item : *actions)
    {
        labels.push_back(item.label);
    }
    screen.Show(labels, [&screen, actions](int index) {
        const auto& item = actions->at(index);
        if (!item.closeMenu)
        {
            ShowPage(screen, actions, index);
        }
        if (item.onSelect)
        {
            item.onSelect();
        }
    }, nullptr, selected);
}
} // namespace

void detail::ShowMenuActions(ChoiceListActor& screen, std::vector<MenuAction> actions)
{
    ShowPage(screen, std::make_shared<const std::vector<MenuAction>>(std::move(actions)), 0);
}

bool IScene::RegisterMenu(MenuDesc desc, MenuHandler handler, MenuItemsProvider provider)
{
    if (desc.id.empty() || !handler || (provider ? !desc.items.empty() : !ValidMenuItems(desc.items)))
    {
        return false;
    }
    const auto id = desc.id;
    return mMenus.try_emplace(id, std::move(desc), std::move(handler), std::move(provider)).second;
}

bool IScene::OpenMenu(const std::string& id)
{
    auto it = mMenus.find(id);
    if (!mApp || it == mMenus.end() || (it->second.screen && it->second.screen->IsOpen()))
    {
        return false;
    }
    auto& menu = it->second;
    const auto& desc = menu.desc;
    const auto supplied = menu.provider ? menu.provider() : std::vector<MenuItemDesc>{};
    const auto& items = menu.provider ? supplied : desc.items;
    if (!ValidMenuItems(items))
    {
        return false;
    }
    if (!menu.screen)
    {
        auto list = StandardUI::Menu();
        list.heading = desc.title;
        list.pauseGame = desc.pauseGame;
        list.allowCancel = desc.allowCancel;
        menu.screen = CreateActor<ChoiceListActor>(list);
    }
    std::vector<MenuAction> actions;
    actions.reserve(items.size());
    for (const auto& item : items)
    {
        actions.push_back({item.label, [&menu, event = item.target] {
            menu.handler(menu.desc.id, event);
        }, item.closeMenu});
    }
    detail::ShowMenuActions(*menu.screen, std::move(actions));
    return true;
}

bool IScene::IsMenuOpen(const std::string& id) const
{
    auto it = mMenus.find(id);
    return it != mMenus.end() && it->second.screen && it->second.screen->IsOpen();
}

bool IScene::CloseMenu(const std::string& id)
{
    if (!IsMenuOpen(id)) return false;
    auto* screen = mMenus.at(id).screen;
    if (mApp->GetUIStack()->GetTop() != screen) return false;
    screen->Hide();
    return true;
}

void IScene::CloseMenus()
{
    for (auto& [id, menu] : mMenus)
    {
        if (menu.screen && menu.screen->IsOpen()) menu.screen->Hide();
    }
}

} // namespace toy::kit
