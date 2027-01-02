#pragma once

#include "KitUI/HUD/HudLayoutDesc.h"
#include <string_view>

namespace toy::kit::gear::hud
{
struct Location
{
    std::vector<HudSlotDesc>* siblings{};
    size_t index{};
    std::string_view parent;

    HudSlotDesc* Slot() const { return siblings ? &siblings->at(index) : nullptr; }
};

inline Location Locate(std::vector<HudSlotDesc>& slots, const std::string& id, std::string_view parent = {})
{
    for (size_t i = 0; i < slots.size(); ++i)
    {
        if (slots[i].id == id)
        {
            return {&slots, i, parent};
        }
        auto child = Locate(slots[i].children, id, slots[i].id);
        if (child.siblings)
        {
            return child;
        }
    }
    return {};
}

inline HudSlotDesc* Find(std::vector<HudSlotDesc>& slots, const std::string& id)
{
    return Locate(slots, id).Slot();
}

// 移動・リサイズ・親変更で共通の逆変換。アンカーとピボットを保ったまま左上を合わせる。
inline void PlaceRect(UILayout& layout, const UIRect& parent, const UIRect& target, bool adjustX, bool adjustY)
{
    if (adjustX)
    {
        if (layout.stretch == UIStretch::Horizontal || layout.stretch == UIStretch::Both)
        {
            layout.stretchMargin.x = (parent.size.x - target.size.x) * .5f;
        }
        else
        {
            layout.size.x = target.size.x;
        }
    }
    if (adjustY)
    {
        if (layout.stretch == UIStretch::Vertical || layout.stretch == UIStretch::Both)
        {
            layout.stretchMargin.y = (parent.size.y - target.size.y) * .5f;
        }
        else
        {
            layout.size.y = target.size.y;
        }
    }
    layout.offset = Vector2::Zero;
    layout.offset = target.pos - layout.Resolve(parent).pos;
}
}
