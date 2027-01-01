#include "KitUI/Menu/Menu.h"
#include "KitUI/Menu/MenuJson.h"
#include "KitUI/Widgets/DetailListActor.h"
#include "KitCore/Flow/GameFlow.h"
#include "UI/ConfirmDialogActor.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "UI/UIStack.h"
#include <memory>
#include <utility>

namespace toy::kit {

namespace {
bool ValidEntries(const std::vector<MenuEntry>& entries)
{
    std::set<std::string> ids;
    for (const auto& entry : entries)
    {
        if (entry.id.empty() || entry.label.empty() || !ids.insert(entry.id).second)
        {
            return false;
        }
    }
    return true;
}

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

bool IScene::RegisterMenu(MenuDesc desc, MenuHandler handler)
{
    if (desc.id.empty() || (!desc.dynamic && !handler) || !desc.ValidSource())
    {
        return false;
    }
    const auto id = desc.id;
    return mMenus.try_emplace(id, std::move(desc), std::move(handler)).second;
}

bool IScene::RegisterMenuProvider(std::string id, MenuContentProvider provider, MenuSelection select)
{
    if (!DefinitionPaths::ValidId(id) || !provider)
    {
        return false;
    }
    return mMenuProviders.try_emplace(std::move(id), std::move(provider), std::move(select)).second;
}

std::vector<std::string> IScene::MenuProviderIds() const
{
    std::vector<std::string> ids;
    for (const auto& [id, provider] : mMenuProviders)
    {
        ids.push_back(id);
    }
    return ids;
}

bool IScene::OpenMenu(const std::string& id)
{
    return ShowMenu(id, nullptr);
}

void IScene::LoadMenus(std::set<std::string> roots, const HudLayoutDesc* replace)
{
    if (replace)
    {
        if (mFlow && mFlow->IsPauseMenuOpen())
        {
            throw std::runtime_error("Close pause menu before reloading");
        }
        for (const auto& [id, menu] : mMenus)
        {
            if (menu.file && IsMenuOpen(id))
            {
                throw std::runtime_error("Close menus before reloading");
            }
        }
        if (!replace->pauseMenu.empty())
        {
            roots.insert(replace->pauseMenu);
        }
        if (mFlow && !mFlow->mPauseDesc.menuId.empty())
        {
            roots.insert(mFlow->mPauseDesc.menuId);
        }
        for (const auto& slot : replace->slots)
        {
            if (slot.menu)
            {
                roots.insert(slot.menu->id);
            }
        }
    }

    decltype(mMenus) next;
    const auto providers = MenuProviderIds();
    for (const auto& root : roots)
    {
        auto tree = ResolveMenus(Paths(), ReadMenu(Paths(), root));
        ValidateMenuTree(tree, mEvents->Registry(), &providers);
        if (replace && (root == replace->pauseMenu || (mFlow && root == mFlow->mPauseDesc.menuId)) &&
            tree.at(root).dynamic)
        {
            throw std::runtime_error("Pause menu requires static actions");
        }
        for (auto& [key, desc] : tree)
        {
            const auto old = mMenus.find(key);
            if (old != mMenus.end() && !old->second.file)
            {
                throw std::runtime_error("Duplicate menu: " + key);
            }
            next.try_emplace(key, std::move(desc), [this](const auto&, const auto& event) { EmitHudEvent(event); }, nullptr, true);
        }
    }
    if (replace)
    {
        std::erase_if(mMenus, [](const auto& entry) {
            if (!entry.second.file)
            {
                return false;
            }
            if (entry.second.screen)
            {
                entry.second.screen->DestroyActor();
            }
            return true;
        });
    }
    mMenus.merge(next);
}

void IScene::RequireMenu(const std::string& id)
{
    LoadMenus({id});
    mMenuRoots.insert(id);
}

bool IScene::ShowMenu(const std::string& id, const UILayout* placement)
{
    if (!mApp || IsMenuOpen(id))
    {
        return false;
    }
    auto it = mMenus.find(id);
    if (it == mMenus.end())
    {
        try
        {
            RequireMenu(id);
            it = mMenus.find(id);
            if (it == mMenus.end())
            {
                return false;
            }
        }
        catch (const std::exception& e)
        {
            toy::LogWarn("Menu %s: %s", id.c_str(), e.what());
            return false;
        }
    }
    auto& menu = it->second;
    const auto& desc = menu.desc;
    auto layout = placement ? *placement : StandardUI::Menu().layout;
    if (!placement)
    {
        layout.size.x = desc.width;
    }
    layout.size.y = 0;
    std::vector<MenuAction> actions;
    if (desc.dynamic)
    {
        const auto& source = *desc.dynamic;
        const auto provider = mMenuProviders.find(source.provider);
        if (provider == mMenuProviders.end())
        {
            toy::LogWarn("Missing menu provider: %s", source.provider.c_str());
            return false;
        }
        auto content = provider->second.content();
        const auto& entries = content.entries;
        if (!ValidEntries(entries))
        {
            return false;
        }
        auto& select = provider->second.select;
        if (source.layout == MenuLayout::DetailList)
        {
            if (!menu.screen)
            {
                menu.screen = CreateActor<DetailListActor>(desc);
            }
            auto* list = static_cast<DetailListActor*>(menu.screen);
            MenuHandler decide;
            if (select)
            {
                decide = [this, list, &source, &callbacks = provider->second](const std::string& menuId, const std::string& key) {
                    auto apply = [this, list, &source, &callbacks, menuId, key](bool yes) {
                        if (!yes || !list->IsOpen())
                        {
                            return;
                        }
                        if (!source.refreshOnSelect)
                        {
                            list->Hide();
                        }
                        auto message = callbacks.select(menuId, key);
                        if (!source.refreshOnSelect || !list->IsOpen())
                        {
                            return;
                        }
                        if (!RefreshDetailMenu(menuId, std::move(message)))
                        {
                            toy::LogWarn("Invalid entries for %s", menuId.c_str());
                            list->Hide();
                            return;
                        }
                    };
                    if (source.question.empty())
                    {
                        apply(true);
                    }
                    else
                    {
                        MenuConfirmation().Show(source.QuestionFor(list->Entries()[list->SelectedIndex()].label),
                                                     std::move(apply));
                    }
                };
            }
            list->Present(layout, std::move(content), std::move(decide));
            return true;
        }
        for (const auto& entry : entries)
        {
            auto label = entry.label;
            if (source.showValue && !entry.value.empty())
            {
                label += "   " + entry.value;
            }
            if (!entry.enabled || !select)
            {
                actions.push_back({label, {}, false});
            }
            else
            {
                actions.push_back({label, [id, key = entry.id, &select] { select(id, key); }});
            }
        }
        if (entries.empty())
        {
            actions.push_back({source.emptyText.empty() ? "—" : source.emptyText, {}, false});
        }
    }
    else
    {
        for (const auto& item : desc.items)
        {
            actions.push_back(BindMenuAction(item, id, false));
        }
    }
    if (!menu.screen)
    {
        auto list = StandardUI::Menu();
        list.heading = desc.title;
        list.itemHeight = desc.itemHeight;
        list.pauseGame = desc.pauseGame;
        list.allowCancel = desc.allowCancel;
        menu.screen = CreateActor<ChoiceListActor>(list);
    }
    auto& list = *static_cast<ChoiceListActor*>(menu.screen);
    list.SetListLayout(layout);
    detail::ShowMenuActions(list, std::move(actions));
    return true;
}

MenuAction IScene::BindMenuAction(const MenuItemDesc& item, const std::string& id, bool pause, MenuHandler handler)
{
    const bool close = item.action != MenuActionType::OpenMenu &&
                       (item.action != MenuActionType::EmitEvent || item.closeMenu);
    auto execute = [this, id, item, pause, close, handler = std::move(handler)] {
        // 確認を挟んだときだけ、決定前に復元した親をここで閉じる。
        if (close && !item.question.empty())
        {
            if (pause && mFlow)
            {
                mFlow->ClosePauseMenu();
            }
            else
            {
                CloseMenu(id);
            }
        }
        switch (item.action)
        {
        case MenuActionType::OpenMenu: OpenMenu(item.target); break;
        case MenuActionType::Close: break;
        case MenuActionType::CloseAll:
            CloseMenus();
            if (mFlow)
            {
                mFlow->ClosePauseMenu();
            }
            break;
        case MenuActionType::EmitEvent:
            if (handler)
            {
                handler(id, item.target);
            }
            else if (pause)
            {
                EmitHudEvent(item.target);
            }
            else
            {
                mMenus.at(id).handler(id, item.target);
            }
            break;
        }
    };
    if (item.question.empty())
    {
        return {item.label, std::move(execute), close};
    }
    return ConfirmedPauseItem(MenuConfirmation(), item.label, item.question, std::move(execute));
}

ConfirmDialogActor& IScene::MenuConfirmation()
{
    if (!mMenuConfirm)
    {
        ConfirmDialogActor::Desc dialog;
        dialog.font = StandardFont();
        dialog.pauseGame = false; // 停止は背後の親メニューに従う。
        mMenuConfirm = CreateActor<ConfirmDialogActor>(dialog);
    }
    return *mMenuConfirm;
}

std::vector<MenuAction> IScene::PauseActions(const std::string& id)
{
    std::vector<MenuAction> result;
    if (id.empty())
    {
        return result;
    }
    try
    {
        if (!mMenus.contains(id))
        {
            LoadMenus({id});
        }
        const auto& menu = mMenus.at(id).desc;
        if (menu.dynamic)
        {
            throw std::runtime_error("Pause menu requires static actions");
        }
        for (const auto& item : menu.items)
        {
            result.push_back(BindMenuAction(item, id, true));
        }
    }
    catch (const std::exception& e) { toy::LogWarn("Pause menu %s: %s", id.c_str(), e.what()); }
    return result;
}

bool IScene::RefreshDetailMenu(const std::string& id, std::string message)
{
    if (!IsMenuOpen(id))
    {
        return false;
    }
    const auto& menu = mMenus.at(id);
    if (!menu.desc.dynamic || menu.desc.dynamic->layout != MenuLayout::DetailList)
    {
        return false;
    }
    auto content = mMenuProviders.at(menu.desc.dynamic->provider).content();
    if (!ValidEntries(content.entries))
    {
        return false;
    }
    static_cast<DetailListActor*>(menu.screen)->Reload(std::move(content), std::move(message));
    return true;
}

bool IScene::IsMenuOpen(const std::string& id) const
{
    auto it = mMenus.find(id);
    return it != mMenus.end() && it->second.screen && it->second.screen->IsOpen();
}

bool IScene::CloseMenu(const std::string& id)
{
    if (!IsMenuOpen(id))
    {
        return false;
    }
    auto* screen = mMenus.at(id).screen;
    if (mApp->GetUIStack()->GetTop() != screen)
    {
        return false;
    }
    screen->Hide();
    return true;
}

void IScene::CloseMenus()
{
    if (mMenuConfirm)
    {
        mMenuConfirm->Hide();
    }
    for (auto& [id, menu] : mMenus)
    {
        if (menu.screen && menu.screen->IsOpen())
        {
            menu.screen->Hide();
        }
    }
}

} // namespace toy::kit
