#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

namespace toy::kit {

enum class MenuActionType { EmitEvent, OpenMenu, Close, CloseAll };

// 定義には表示データとイベント名だけを保持する。処理と動的な供給元は Scene に登録する。
struct MenuItemDesc
{
    std::string label;
    std::string target; // イベント名または遷移先 ID
    bool closeMenu{true}; // EmitEvent の通知前に閉じる
    MenuActionType action{MenuActionType::EmitEvent};
    std::string question;
    bool operator==(const MenuItemDesc&) const = default;
};

enum class MenuLayout { ChoiceList, DetailList };

struct DynamicMenuDesc
{
    std::string provider;
    MenuLayout layout{MenuLayout::DetailList};
    int visibleRows{6};
    std::string emptyText;
    bool showIcon{true};
    bool showValue{true};
    bool showDescription{true};
    bool showStatus{};
    bool showDisabledReason{};
    bool refreshOnSelect{};
    std::string actionLabel, question;

    std::string QuestionFor(const std::string& label) const
    {
        auto result = question;
        for (size_t pos = 0; (pos = result.find("{label}", pos)) != std::string::npos; pos += label.size())
        {
            result.replace(pos, 7, label);
        }
        return result;
    }
    bool operator==(const DynamicMenuDesc&) const = default;
};

struct MenuDesc
{
    std::string id;
    std::string title;
    bool pauseGame{};
    bool allowCancel{true};
    std::vector<MenuItemDesc> items;
    float width{300.f};
    float itemHeight{36.f};
    std::optional<DynamicMenuDesc> dynamic; // items と排他
    void Validate() const;
    bool ValidSource() const;
    bool operator==(const MenuDesc&) const = default;
};

inline bool ValidMenuItems(const std::vector<MenuItemDesc>& items)
{
    return !items.empty() && std::ranges::all_of(items, [](const MenuItemDesc& item) {
        if (item.label.empty())
        {
            return false;
        }
        switch (item.action)
        {
        case MenuActionType::EmitEvent:
        case MenuActionType::OpenMenu: return !item.target.empty();
        case MenuActionType::Close:
        case MenuActionType::CloseAll: return item.target.empty();
        }
        return false;
    });
}

} // namespace toy::kit
