#pragma once

#include <lua.hpp>
#include <cstdio>
#include <exception>

namespace toy::kit::detail {

// Lua は C ビルド。luaL_error の longjmp が catch や C++ のデストラクタを
// 飛び越えないように、例外の内容だけをコピーして catch の外で送出する。
template<lua_CFunction Function>
int LuaCallback(lua_State* state)
{
    char message[1024];
    try
    {
        return Function(state);
    }
    catch (const std::exception& error)
    {
        std::snprintf(message, sizeof(message), "%s", error.what());
    }
    catch (...)
    {
        std::snprintf(message, sizeof(message), "unknown exception");
    }
    return luaL_error(state, "C++ exception: %s", message);
}

} // namespace toy::kit::detail
