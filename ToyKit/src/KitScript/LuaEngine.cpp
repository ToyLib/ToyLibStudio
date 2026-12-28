#include "KitScript/LuaEngine.h"
#include "Utils/Log.h"
#include "LuaCallback.h"
#include <atomic>
#include "../CharacterProfile.h"
#ifdef TOY_CHARACTER_PROFILE
#include <unordered_set>
namespace toy::kit::profile {
static thread_local std::unordered_set<lua_State*> states;
std::size_t LuaBytes()
{
    std::size_t bytes = 0;
    for (auto* state : states)
    {
        bytes += std::size_t(lua_gc(state, LUA_GCCOUNT)) * 1024 + lua_gc(state, LUA_GCCOUNTB);
    }
    return bytes;
}
void CollectLua()
{
    for (auto* state : states)
    {
        lua_gc(state, LUA_GCCOLLECT);
    }
}
}
#endif

namespace toy::kit {

bool LuaModules::ValidName(std::string_view name)
{
    constexpr std::string_view allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
    return !name.empty() && name.size() <= 128 && name.find_first_not_of(allowed) == name.npos;
}

void LuaLog::Append(std::string_view text)
{
    constexpr std::size_t limit = 1024;
    if (mLines.size() >= 200)
    {
        mLines.pop_front();
    }
    if (text.size() <= limit)
    {
        mLines.emplace_back(text);
    }
    else
    {
        auto end = limit;
        while (end && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
        {
            --end;
        }
        mLines.emplace_back(std::string(text.substr(0, end)) + "...");
    }
}

namespace {

// Lua の命令数を初期化処理と各コールバックごとに制限する。C 関数内の実行時間は対象外。
constexpr int InstructionLimit = 100'000;

int Traceback(lua_State* state)
{
    const auto* message = lua_tostring(state, 1);
    luaL_traceback(state, state, message ? message : "Lua raised a non-string error", 1);
    return 1;
}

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
        if (i > 1)
        {
            luaL_addchar(&line, '\t');
        }
        luaL_tolstring(state, i, nullptr);
        luaL_addvalue(&line);
    }
    luaL_pushresult(&line);
    std::size_t size;
    const char* text = lua_tolstring(state, -1, &size);
    toy::Log("[Lua] %s", text);
    if (auto* log = static_cast<LuaLog*>(lua_touserdata(state, lua_upvalueindex(1))))
    {
        log->Append({text, size});
    }
    return 0;
}

// VM の寿命中は LuaEngine がソースを保持する。読み込み失敗時は旧 VM の参照を維持する。
bool CompileModule(lua_State* state, const char* name)
{
    const auto* modules = static_cast<const LuaModules*>(lua_touserdata(state, lua_upvalueindex(1)));
    const auto it = modules->sources.find(name);
    if (it == modules->sources.end() || !it->second.source)
    {
        lua_pushfstring(state, "Cannot read Lua module: %s", name);
        return false;
    }
    const auto& module = it->second;
    return luaL_loadbufferx(state, module.source->data(), module.source->size(),
                            module.chunkName.c_str(), "t") == LUA_OK;
}

int Require(lua_State* state)
{
    std::size_t size;
    const char* name = luaL_checklstring(state, 1, &size);
    std::string_view leaf(name, size);
    if (leaf.starts_with(LuaModules::UtilitiesPrefix))
    {
        leaf.remove_prefix(LuaModules::UtilitiesPrefix.size());
    }
    luaL_argcheck(state, LuaModules::ValidName(leaf), 1, "invalid module name");

    // キャッシュは Lua 環境ごとに持ち、読み込み中だけ false を置いて循環を検出する。
    const int cache = lua_upvalueindex(2);
    if (lua_getfield(state, cache, name) != LUA_TNIL)
    {
        if (!lua_toboolean(state, -1))
        {
            return luaL_error(state, "circular require: %s", name);
        }
        return 1;
    }
    lua_pop(state, 1);
    if (!CompileModule(state, name))
    {
        return lua_error(state);
    }
    lua_pushboolean(state, false);
    lua_setfield(state, cache, name);
    lua_call(state, 0, 1);
    if (!lua_istable(state, -1))
    {
        return luaL_error(state, "module %s must return a table", name);
    }
    lua_pushvalue(state, -1);
    lua_setfield(state, cache, name);
    return 1;
}

void OpenLibraries(lua_State* state, LuaLog* log)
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
    lua_pushlightuserdata(state, log);
    lua_pushcclosure(state, detail::LuaCallback<Print>, 1);
    lua_setglobal(state, "print");
}

} // namespace

namespace {
std::atomic<int> liveStates{};
lua_State* NewState()
{
    auto* state = luaL_newstate();
    if (state)
    {
        ++liveStates;
    }
#ifdef TOY_CHARACTER_PROFILE
    if (state)
    {
        profile::states.insert(state);
    }
#endif
    return state;
}
}

int LuaEngine::LiveStates() { return liveStates.load(); }

std::string LuaEngine::CheckSyntax(std::string_view source)
{
    std::unique_ptr<lua_State, Close> state(NewState());
    if (!state)
    {
        return "Cannot create Lua state";
    }
    if (luaL_loadbufferx(state.get(), source.data(), source.size(), "@script", "t") == LUA_OK)
    {
        return {};
    }
    return lua_tostring(state.get(), -1);
}

void LuaEngine::Close::operator()(lua_State* state) const
{
#ifdef TOY_CHARACTER_PROFILE
    profile::states.erase(state);
#endif
    lua_close(state);
    --liveStates;
}

bool LuaEngine::LoadSource(std::string_view source, const std::string& name,
                           std::shared_ptr<const LuaModules> modules)
{
    std::unique_ptr<lua_State, Close> next(NewState());
    if (!next)
    {
        mError = "Cannot create Lua state";
        return false;
    }
    OpenLibraries(next.get(), mConsole);
    if (modules)
    {
        lua_pushlightuserdata(next.get(), const_cast<LuaModules*>(modules.get()));
        lua_newtable(next.get());
        lua_pushcclosure(next.get(), detail::LuaCallback<Require>, 2);
        lua_setglobal(next.get(), "require");
    }
    if (luaL_loadbufferx(next.get(), source.data(), source.size(), ("@" + name).c_str(), "t") != LUA_OK)
    {
        return CaptureError(next.get());
    }
    if (!Run(next.get(), 0, mModule ? 1 : 0))
    {
        return false;
    }
    mState = std::move(next);
    mModules = std::move(modules);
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
    if (argument)
    {
        lua_pushnumber(mState.get(), *argument);
    }
    return Run(mState.get(), argument ? 1 : 0);
}

bool LuaEngine::Run(lua_State* state, int arguments, int results)
{
    const int handler = lua_gettop(state) - arguments;
    lua_pushcfunction(state, Traceback);
    lua_insert(state, handler);
    lua_sethook(state, StopLoop, LUA_MASKCOUNT, InstructionLimit);
    const int result = lua_pcall(state, arguments, results, handler);
    lua_remove(state, handler);
    lua_sethook(state, nullptr, 0, 0);
    if (result != LUA_OK)
    {
        return CaptureError(state);
    }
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
