#pragma once
#include "KitEvent/EventDesc.h"
#include <lua.hpp>
#include <optional>
#include <stdexcept>
#include <utility>

namespace toy::kit::detail {
// ctx:emitSignal(name, scope, payload) の引数を描画やキャラクターの状態から独立して読む。
template<class Emit>
int EmitLuaSignal(lua_State* L, Emit emit)
{
    size_t length = 0;
    const char* text = luaL_checklstring(L, 2, &length);
    const std::string_view name(text, length);
    if (lua_gettop(L) > 4 || !EventDesc::ValidName(name))
    {
        return luaL_error(L, "Invalid Behavior event");
    }
    std::optional<EventScope> route;
    if (!lua_isnoneornil(L, 3))
    {
        size_t size = 0;
        const char* target = luaL_checklstring(L, 3, &size);
        route = ParseEventScope({target, size});
    }
    EventPayload payload;
    if (!lua_isnoneornil(L, 4))
    {
        if (!lua_istable(L, 4))
        {
            throw std::invalid_argument("Expected event payload table");
        }
        lua_pushnil(L);
        while (lua_next(L, 4))
        {
            if (lua_type(L, -2) != LUA_TSTRING)
            {
                throw std::invalid_argument("Expected event field name");
            }
            auto& value = payload[lua_tostring(L, -2)];
            switch (lua_type(L, -1))
            {
                case LUA_TBOOLEAN: value = bool(lua_toboolean(L, -1)); break;
                case LUA_TNUMBER:
                    if (lua_isinteger(L, -1))
                    {
                        value = std::int64_t(lua_tointeger(L, -1));
                    }
                    else
                    {
                        value = double(lua_tonumber(L, -1));
                    }
                    break;
                case LUA_TSTRING: value = std::string(lua_tostring(L, -1)); break;
                default: throw std::invalid_argument("Invalid event field value");
            }
            lua_pop(L, 1);
        }
    }
    emit(EventEmissionDesc{std::string(name),std::move(payload),route});
    return 0;
}
}
