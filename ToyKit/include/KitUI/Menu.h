#pragma once

#include "KitUI/MenuDesc.h"
#include "UI/ChoiceListActor.h"
#include <functional>

namespace toy::kit {

using MenuHandler = std::function<void(const std::string& menuId, const std::string& event)>;
using MenuItemsProvider = std::function<std::vector<MenuItemDesc>()>;

// 表示中だけ使う実行用の項目。Desc にコールバックを持ち込まない。
struct MenuAction
{
    std::string label;
    std::function<void()> onSelect;
    bool closeMenu { true };
};

namespace detail {
void ShowMenuActions(ChoiceListActor& screen, std::vector<MenuAction> actions);
}

} // namespace toy::kit
