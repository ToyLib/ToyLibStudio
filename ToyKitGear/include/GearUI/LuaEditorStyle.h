#pragma once

#include "GearUI/Theme.h"
#include "GearUI/LuaSource.h"
#include <imgui.h>

// ToyLua と Behavior Designer の Lua 本文に共通の表示設定。
namespace lua_editor {
inline constexpr float FontSize = 20.f;
inline ImU32 Background() { return toy::kit::gear::theme::IsLight() ? IM_COL32(250,252,253,255) : IM_COL32(31, 31, 36, 255); }
inline ImU32 Gutter() { return toy::kit::gear::theme::IsLight() ? IM_COL32(231,237,241,255) : IM_COL32(27, 27, 32, 255); }
inline ImU32 LineNumber() { return toy::kit::gear::theme::IsLight() ? IM_COL32(78,94,108,255) : IM_COL32(139, 139, 151, 255); }
inline ImU32 ErrorNumber() { return toy::kit::gear::theme::IsLight() ? IM_COL32(173,27,20,255) : IM_COL32(255, 125, 106, 255); }
inline constexpr ImU32 ErrorLine = IM_COL32(239, 74, 74, 45);

inline ImU32 TokenColor(toy::kit::gear::LuaSource::Kind kind, bool apiCall)
{
    using Kind = toy::kit::gear::LuaSource::Kind;
    switch (kind)
    {
    case Kind::Keyword:
    case Kind::Literal:
    case Kind::Self:     return toy::kit::gear::theme::IsLight() ? IM_COL32(155,28,95,255) : IM_COL32(255, 122, 178, 255);
    case Kind::Number:   return toy::kit::gear::theme::IsLight() ? IM_COL32(122,83,0,255) : IM_COL32(217, 201, 124, 255);
    case Kind::String:   return toy::kit::gear::theme::IsLight() ? IM_COL32(168,49,26,255) : IM_COL32(255, 129, 112, 255);
    case Kind::Comment:  return toy::kit::gear::theme::IsLight() ? IM_COL32(80,105,116,255) : IM_COL32(138, 153, 169, 255);
    case Kind::Function:
        if (apiCall)
        {
            return toy::kit::gear::theme::IsLight() ? IM_COL32(98,53,164,255) : IM_COL32(196, 159, 255, 255);
        }
        return toy::kit::gear::theme::IsLight() ? IM_COL32(0,100,106,255) : IM_COL32(103, 215, 217, 255);
    default:             return toy::kit::gear::theme::IsLight() ? IM_COL32(26,43,56,255) : IM_COL32(233, 233, 235, 255);
    }
}
} // namespace lua_editor
