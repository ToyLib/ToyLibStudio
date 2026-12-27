#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace toy::kit {

// 定義には表示データとイベント名だけを保持する。処理と動的な供給元は Scene に登録する。
struct MenuItemDesc
{
    std::string label;
    std::string event;
    bool closeMenu { true };
};

struct MenuDesc
{
    std::string id;
    std::string title;
    bool pauseGame { false };
    bool allowCancel { true };
    std::vector<MenuItemDesc> items;
};

inline bool ValidMenuItems(const std::vector<MenuItemDesc>& items)
{
    return !items.empty() && std::ranges::all_of(items, [](const MenuItemDesc& item) {
        return !item.label.empty() && !item.event.empty();
    });
}

} // namespace toy::kit
