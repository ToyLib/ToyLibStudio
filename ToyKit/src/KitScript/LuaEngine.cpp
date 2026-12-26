#include "KitScript/LuaEngine.h"
#include "KitCore/DefinitionPaths.h"
#include "Utils/Log.h"
#include "LuaCallback.h"
#include <fstream>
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

bool ReadScript(const std::filesystem::path& path, std::string& source)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    if (size < 0)
    {
        return false;
    }
    source.resize(static_cast<std::size_t>(size));
    file.seekg(0);
    return static_cast<bool>(file.read(source.data(), size));
}

// lua_error / lua_call の前に C++ のローカル変数を破棄する。
constexpr std::string_view UtilitiesPrefix = "ToyKit.Utilities.";

bool CompileModule(lua_State* state, const char* name, bool utility)
{
    const auto* root = reinterpret_cast<const char8_t*>(lua_tostring(state, lua_upvalueindex(utility ? 3 : 1)));
    if (!root || !*root)
    {
        lua_pushfstring(state, "No module root for %s", name);
        return false;
    }
    std::filesystem::path directory(root);
    std::error_code ec;
    const char* leaf = name;
    if (utility)
    {
        leaf += UtilitiesPrefix.size();
        for (const auto& part : {directory.parent_path(), directory})
        {
            if (!std::filesystem::is_directory(std::filesystem::symlink_status(part, ec)))
            {
                lua_pushfstring(state, "Cannot read Lua module: %s", name);
                return false;
            }
        }
    }
    const auto path = directory / DefinitionPaths::LuaFile(std::string(leaf));
    std::string source;
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(path, ec)) ||
        !ReadScript(path, source))
    {
        lua_pushfstring(state, "Cannot read Lua module: %s", name);
        return false;
    }
    return luaL_loadbufferx(state, source.data(), source.size(),
                            ("@" + path.generic_string()).c_str(), "t") == LUA_OK;
}

int Require(lua_State* state)
{
    std::size_t size;
    const char* name = luaL_checklstring(state, 1, &size);
    constexpr std::string_view allowed = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
    std::string_view leaf(name, size);
    const bool utility = leaf.starts_with(UtilitiesPrefix);
    if (utility)
    {
        leaf.remove_prefix(UtilitiesPrefix.size());
    }
    luaL_argcheck(state, !leaf.empty() && leaf.size() <= 128 && leaf.find_first_not_of(allowed) == leaf.npos,
                  1, "invalid module name");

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
    if (!CompileModule(state, name, utility))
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

bool LuaEngine::LoadFile(const std::filesystem::path& path)
{
    std::string source;
    if (!ReadScript(path, source))
    {
        mError = "Cannot read Lua script: " + path.generic_string();
        return false;
    }
    std::error_code error;
    const auto root = std::filesystem::absolute(path, error).parent_path();
    if (error)
    {
        mError = error.message();
        return false;
    }
    return Load(source, path.generic_string(), &root);
}

bool LuaEngine::LoadSource(std::string_view source, const std::string& name)
{
    return Load(source, name, nullptr);
}

bool LuaEngine::Load(std::string_view source, const std::string& name, const std::filesystem::path* root)
{
    std::unique_ptr<lua_State, Close> next(NewState());
    if (!next)
    {
        mError = "Cannot create Lua state";
        return false;
    }
    OpenLibraries(next.get(), mConsole);
    if (root || !mUtilityDirectory.empty())
    {
        const auto pushPath = [&](const std::filesystem::path& path) {
            const auto bytes = path.u8string();
            lua_pushlstring(next.get(), reinterpret_cast<const char*>(bytes.data()), bytes.size());
        };
        pushPath(root ? *root : std::filesystem::path{});
        lua_newtable(next.get());
        pushPath(mUtilityDirectory);
        lua_pushcclosure(next.get(), detail::LuaCallback<Require>, 3);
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
