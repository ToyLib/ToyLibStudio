#include "KitScript/LuaAPIRegistry.h"
#include "KitScript/LuaBehavior.h"
#include <lua.hpp>
#include <algorithm>
#include <cmath>
#include <climits>
#include <map>

namespace toy::kit {

namespace {
auto& Catalog()
{
    static std::map<std::string, std::vector<LuaAPIRegistry::Info>, std::less<>> catalog;
    return catalog;
}
}

void LuaAPIRegistry::Publish(std::string game) const
{
    if (!Catalog().emplace(std::move(game), mEntries).second)
        throw std::invalid_argument("Duplicate Lua API catalog");
}

const std::vector<LuaAPIRegistry::Info>& LuaAPIRegistry::Published(std::string_view game)
{
    static const std::vector<Info> empty;
    const auto it = Catalog().find(game);
    return it == Catalog().end() ? empty : it->second;
}

size_t LuaAPIRegistry::Insert(Info info)
{
    const auto& name = info.name;
    static constexpr std::string_view reserved[] = {
        "and","break","do","else","elseif","end","false","for","function","global","goto",
        "if","in","local","nil","not","or","repeat","return","then","true","until","while"
    };
    if ((info.kind == Kind::Function && std::ranges::find(reserved, name) != std::end(reserved)) ||
        name.empty() || (name.front() >= '0' && name.front() <= '9') ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos)
        throw std::invalid_argument("Invalid Lua API name: " + name);
    for (const auto& entry : mEntries)
        if (entry.kind == info.kind && entry.name == name)
            throw std::invalid_argument("Duplicate Lua API: " + name);
    mEntries.push_back(std::move(info));
    return mEntries.size() - 1;
}

void LuaAPIRegistry::Standard(Info info, Native native)
{
    const auto index = Insert(std::move(info));
    if (native) mBindings.push_back({index, native, {}, {}});
}

void LuaAPIRegistry::AliasOnSelf(std::string_view name)
{
    if (name == "game") throw std::invalid_argument("Reserved Lua API name");
    for (const auto& entry : LuaBehavior::StandardAPI().Entries())
        if (entry.name == name) throw std::invalid_argument("Reserved Lua API name: " + entry.name);
    for (auto& entry : mEntries)
        if (entry.kind == Kind::Function && entry.name == name)
        {
            entry.legacySelf = true;
            return;
        }
    throw std::invalid_argument("Unknown game API: " + std::string(name));
}

void LuaAPIRegistry::Event(std::string name, std::string signature, std::string description, std::string example, Callback callback)
{
    Insert({Kind::Event, CallbackScope(callback), std::move(name), std::move(signature),
            std::move(description), {}, std::move(example)});
}

void LuaAPIRegistry::Action(std::string name, std::string description)
{
    const auto example = "return \"" + name + "\"";
    Insert({Kind::Action, Scope::Player, std::move(name), example, std::move(description), "onInput", example});
}

void LuaAPIRegistry::Parameter(std::string name, float initial)
{
    const auto signature = "parameters." + name + " = " + std::to_string(initial);
    Insert({Kind::Parameter, Scope::Common, std::move(name), signature,
            "キャラクターごとに変更できる数値", {}, {}});
}

void LuaAPIRegistry::Install(lua_State* state, LuaBehavior& owner) const
{
    for (const auto& binding : mBindings)
    {
        const auto& entry = mEntries[binding.index];
        if (owner.mEnvironment && !entry.AvailableIn(*owner.mEnvironment)) continue;
        lua_pushlightuserdata(state, &owner);
        if (binding.native) lua_pushcclosure(state, binding.native, 1);
        else
        {
            lua_pushinteger(state, &binding - mBindings.data());
            lua_pushcclosure(state, Dispatch, 2);
        }
        if (entry.legacySelf)
        {
            // スタックは self, self.game, 関数。互換名も同じクロージャを使う。
            lua_pushvalue(state, -1);
            lua_setfield(state, -4, entry.name.c_str());
        }
        lua_setfield(state, -2, entry.name.c_str());
    }
}

int LuaAPIRegistry::Dispatch(lua_State* state)
{
    auto& owner = LuaBehavior::Current(state);
    const auto& api = owner.mGame;
    const auto& binding = api.mBindings[lua_tointeger(state, lua_upvalueindex(2))];
    const auto& info = api.mEntries[binding.index];
    if (info.scope == Scope::Notify && !owner.mReaction)
        return luaL_error(state, "%s requires Notify", info.name.c_str());
    if (!info.event.empty() && info.event != owner.mCallback)
        return luaL_error(state, "%s requires %s", info.name.c_str(), info.event.c_str());
    if (!lua_istable(state, 1) || lua_gettop(state) != static_cast<int>(binding.types.size()) + 1)
        return luaL_error(state, "expected %s", info.signature.c_str());

    // Lua エラーの longjmp が C++ の一時オブジェクトを飛び越えないようにする。
    try
    {
        std::vector<Value> args;
        for (size_t i = 0; i < binding.types.size(); ++i)
        {
            const int slot = static_cast<int>(i) + 2;
            const auto type = lua_type(state, slot);
            const auto expected = binding.types[i];
            if (expected == 1 && type == LUA_TBOOLEAN) args.emplace_back(lua_toboolean(state, slot) != 0);
            else if (expected == 2 && type == LUA_TNUMBER)
            {
                // parameters の数値は 6.0 のような浮動小数点で渡される場合がある。
                int exact = 0;
                const auto value = lua_tointegerx(state, slot, &exact);
                if (!exact || value < INT_MIN || value > INT_MAX)
                    throw std::invalid_argument("expected integer for " + info.signature);
                args.emplace_back(static_cast<int>(value));
            }
            else if (expected == 3 && type == LUA_TNUMBER && std::isfinite(static_cast<float>(lua_tonumber(state, slot))))
                args.emplace_back(static_cast<float>(lua_tonumber(state, slot)));
            else if (expected == 4 && type == LUA_TSTRING)
                args.emplace_back(std::string(lua_tostring(state, slot), lua_rawlen(state, slot)));
            else throw std::invalid_argument("invalid argument " + std::to_string(i + 1) + " for " + info.signature);
        }
        LuaContext context(owner);
        const auto result = binding.handler(context, args);
        switch (result.index())
        {
        case 0: return 0;
        case 1: lua_pushboolean(state, std::get<bool>(result)); break;
        case 2: lua_pushinteger(state, std::get<int>(result)); break;
        case 3:
            if (!std::isfinite(std::get<float>(result))) throw std::invalid_argument("non-finite result");
            lua_pushnumber(state, std::get<float>(result));
            break;
        case 4:
            lua_pushlstring(state, std::get<std::string>(result).data(), std::get<std::string>(result).size());
            break;
        }
        return 1;
    }
    catch (const std::exception& e) { lua_pushfstring(state, "%s: %s", info.name.c_str(), e.what()); }
    catch (...) { lua_pushfstring(state, "%s: C++ exception", info.name.c_str()); }
    return lua_error(state);
}

} // namespace toy::kit
