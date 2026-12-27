#pragma once
#include "KitUI/Menu.h"

namespace toy::kit {
// 表示行だけを確保し、選択中の項目を下段に表示する。
class DetailListActor final : public UIScreen
{
public:
    DetailListActor(Application* app, const MenuDesc& desc);
    void Present(UILayout layout, std::vector<MenuEntry> entries, MenuHandler select);
    int SelectedIndex() const { return selected; }
    int FirstRow() const { return first; }
    const std::vector<MenuEntry>& Entries() const { return entries; }
private:
    void OnUIInput(const UIInput& input) override;
    void OnLayoutChanged(const UIRect&) override { if (IsVisible()) Refresh(); }
    void OnShow() override { Refresh(); }
    void OnHidden() override;
    void Refresh();

    MenuDesc desc;
    UIFrame frame;
    NineSliceSpriteComponent *cursor, *separator, *icon;
    TextSpriteComponent *title, *position, *description, *empty;
    struct Row { TextSpriteComponent *label, *value; };
    std::vector<Row> rows;
    std::vector<MenuEntry> entries;
    MenuHandler select;
    int selected = 0, first = 0;
};
} // namespace toy::kit
