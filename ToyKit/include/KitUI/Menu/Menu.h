#pragma once

#include "KitUI/Menu/MenuDesc.h"
#include "UI/ChoiceListActor.h"
#include <functional>

namespace toy::kit {

using MenuHandler = std::function<void(const std::string& menuId, const std::string& event)>;
// 動的な一覧の表示値。定義 JSON に保存せず、開くたびに再取得する。
struct MenuEntry
{
    std::string id, label, value, description, icon;
    bool enabled{true};
    std::string disabledReason;
};

struct MenuContent
{
    std::string status;
    std::vector<MenuEntry> entries;
};
// 決定後に詳細一覧の下部へ表示する結果。空文字なら操作案内を表示する。
using MenuSelection = std::function<std::string(const std::string& menuId, const std::string& entryId)>;
using MenuContentProvider = std::function<MenuContent()>;

// 表示中だけ使う実行用の項目。Desc にコールバックを持ち込まない。
struct MenuAction
{
    std::string label;
    std::function<void()> onSelect;
    bool closeMenu{true};
};

namespace detail {
void ShowMenuActions(ChoiceListActor& screen, std::vector<MenuAction> actions);
}

} // namespace toy::kit
