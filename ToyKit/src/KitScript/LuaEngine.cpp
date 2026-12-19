#include "KitScript/LuaEngine.h"
#include "Utils/Log.h"
#include <lua.hpp>
#include <fstream>

namespace toy::kit {
namespace {

// Lua の命令数を初期化処理と各コールバックごとに制限する。C 関数内の実行時間は対象外。
constexpr int InstructionLimit = 100'000;

void StopLoop(lua_State* state, lua_Debug*)
{
    luaL_error(state, "Lua instruction limit exceeded");
}

int Print(lua_State* state)
{
    const int count = lua_gettop(state);
    luaL_Buffer line;
    luaL_buffinit(state, &line);
    for (int i = 1; i <= count; ++i)
    {
        if (i > 1) luaL_addchar(&line, '\t');
        luaL_tolstring(state, i, nullptr);
        luaL_addvalue(&line);
    }
    luaL_pushresult(&line);
    toy::Log("[Lua] %s", lua_tostring(state, -1));
    return 0;
}

void OpenLibraries(lua_State* state)
{
    luaL_openselectedlibs(state, LUA_GLIBK | LUA_MATHLIBK | LUA_STRLIBK |
                          LUA_TABLIBK | LUA_UTF8LIBK, 0);
    // スクリプトからの追加読み込み、終了処理の登録、命令上限エラーの捕捉を許可しない。
    for (const char* name : {"dofile", "loadfile", "load", "collectgarbage",
                             "setmetatable", "pcall", "xpcall", "warn"})
    {
        lua_pushnil(state);
        lua_setglobal(state, name);
    }
    lua_pushcfunction(state, Print);
    lua_setglobal(state, "print");
}

} // namespace

void LuaEngine::Close::operator()(lua_State* state) const
{
    lua_close(state);
}

bool LuaEngine::LoadFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size < 0)
    {
        mError = "Cannot open Lua script: " + path.generic_string();
        return false;
    }
    std::string source(static_cast<std::size_t>(size), '\0');
    file.seekg(0);
    if (!file.read(source.data(), size))
    {
        mError = "Cannot read Lua script: " + path.generic_string();
        return false;
    }
    return LoadSource(source, path.generic_string());
}

bool LuaEngine::LoadSource(std::string_view source, const std::string& name)
{
    std::unique_ptr<lua_State, Close> next(luaL_newstate());
    if (!next)
    {
        mError = "Cannot create Lua state";
        return false;
    }
    OpenLibraries(next.get());
    if (luaL_loadbufferx(next.get(), source.data(), source.size(), ("@" + name).c_str(), "t") != LUA_OK)
        return CaptureError(next.get());
    if (!Run(next.get(), 0)) return false;
    mState = std::move(next);
    return true;
}

bool LuaEngine::Call(const std::string& function)
{
    return CallImpl(function, nullptr);
}

bool LuaEngine::Call(const std::string& function, double argument)
{
    return CallImpl(function, &argument);
}

bool LuaEngine::CallImpl(const std::string& function, const double* argument)
{
    if (!mState)
    {
        mError = "No Lua script loaded";
        return false;
    }
    if (lua_getglobal(mState.get(), function.c_str()) != LUA_TFUNCTION)
    {
        lua_pop(mState.get(), 1);
        mError = "Lua function not found: " + function;
        return false;
    }
    if (argument) lua_pushnumber(mState.get(), *argument);
    return Run(mState.get(), argument ? 1 : 0);
}

bool LuaEngine::Run(lua_State* state, int arguments, int results)
{
    lua_sethook(state, StopLoop, LUA_MASKCOUNT, InstructionLimit);
    const int result = lua_pcall(state, arguments, results, 0);
    lua_sethook(state, nullptr, 0, 0);
    if (result != LUA_OK) return CaptureError(state);
    mError.clear();
    return true;
}

bool LuaEngine::CaptureError(lua_State* state)
{
    const char* message = lua_tostring(state, -1);
    mError = message ? message : "Lua raised a non-string error";
    lua_pop(state, 1);
    return false;
}

} // namespace toy::kit
