#pragma once
#include "KitUI/Menu/MenuJson.h"

namespace toy::kit::gear {
// テスト中の定義は開始時のコピー。ゲーム側のハンドラーは保持しない。
class MenuPreview
{
    struct Page { std::string id; int index{}; };
    MenuTree menus;
    std::vector<Page> pages;
public:
    int sampleCount{8};
    bool asking{};
    bool sampleDisabled{};
    std::vector<std::string> events;
    void Start(MenuTree tree, const std::string& id)
    {
        menus = std::move(tree);
        pages = {{id}};
        sampleDisabled = false;
        events.clear();
        asking = false;
    }
    bool Active() const { return !pages.empty(); }
    const MenuDesc& Current() const { return menus.at(pages.back().id); }
    int& Index() { return pages.back().index; }
    void Move(int step)
    {
        if (!Active() || asking)
        {
            return;
        }
        const int n = Current().dynamic ? sampleCount : int(Current().items.size());
        if (!n)
        {
            return;
        }
        Index() = (Index() + step + n) % n;
    }
    void Back()
    {
        if (asking)
        {
            asking = false;
        }
        else if (Active() && Current().allowCancel)
        {
            pages.pop_back();
        }
    }
    void Decide()
    {
        if (!Active())
        {
            return;
        }
        if (Current().dynamic)
        {
            if (!sampleCount || sampleDisabled)
            {
                return;
            }
            const auto& spec = *Current().dynamic;
            if (!asking && !spec.question.empty())
            {
                asking = true;
                return;
            }
            asking = false;
            events.push_back(spec.provider + " → #" + std::to_string(Index()+1));
            if (!spec.refreshOnSelect)
            {
                pages.pop_back();
            }
            return;
        }
        const auto& item = Current().items.at(Index());
        if (!asking && !item.question.empty())
        {
            asking = true;
            return;
        }
        asking = false;
        switch (item.action)
        {
        case MenuActionType::OpenMenu: pages.push_back({item.target}); break;
        case MenuActionType::Close: pages.pop_back(); break;
        case MenuActionType::CloseAll: pages.clear(); break;
        case MenuActionType::EmitEvent:
            events.push_back(Current().id + " → " + item.target);
            if (item.closeMenu)
            {
                pages.pop_back();
            }
            break;
        }
    }
};
} // namespace toy::kit::gear
