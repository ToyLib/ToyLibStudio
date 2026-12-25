#pragma once

#include "LuaSource.h"
#include <imgui.h>

// ToyLua と Behavior Designer の Lua 本文に共通の表示設定。
namespace lua_editor {
inline constexpr float FontSize = 20.f;
inline constexpr ImU32 Background = IM_COL32(31, 31, 36, 255);
inline constexpr ImU32 Gutter = IM_COL32(27, 27, 32, 255);
inline constexpr ImU32 LineNumber = IM_COL32(139, 139, 151, 255);
inline constexpr ImU32 ErrorNumber = IM_COL32(255, 125, 106, 255);
inline constexpr ImU32 ErrorLine = IM_COL32(239, 74, 74, 45);

inline ImU32 TokenColor(character_designer::LuaSource::Kind kind, bool apiCall)
{
    using Kind = character_designer::LuaSource::Kind;
    switch (kind)
    {
    case Kind::Keyword:
    case Kind::Literal:
    case Kind::Self:     return IM_COL32(255, 122, 178, 255);
    case Kind::Number:   return IM_COL32(217, 201, 124, 255);
    case Kind::String:   return IM_COL32(255, 129, 112, 255);
    case Kind::Comment:  return IM_COL32(138, 153, 169, 255);
    case Kind::Function:
        if (apiCall)
            return IM_COL32(196, 159, 255, 255);
        return IM_COL32(103, 215, 217, 255);
    default:             return IM_COL32(233, 233, 235, 255);
    }
}
} // namespace lua_editor
