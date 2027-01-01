#include "KitGameplay/Projectile/ProjectileBehavior.h"
#include "KitScript/LuaEngine.h"
#include <lua.hpp>
#include <cmath>
#include <stdexcept>

namespace toy::kit {

namespace {
// 各弾が参照した標準ライブラリだけを複製する。乱数の状態も弾ごとに持つ。
int LookupGlobal(lua_State* L)
{
    lua_pushglobaltable(L);
    lua_pushvalue(L, 2);
    if (lua_rawget(L, -2) != LUA_TTABLE)
    {
        return 1;
    }

    if (std::string_view(lua_tostring(L, 2)) == LUA_MATHLIBNAME)
    {
        luaopen_math(L);
    }
    else
    {
        lua_newtable(L);
        lua_pushnil(L);
        while (lua_next(L, -3))
        {
            lua_pushvalue(L, -2);
            lua_insert(L, -2);
            lua_rawset(L, -4);
        }
    }
    lua_pushvalue(L, 2);
    lua_pushvalue(L, -2);
    lua_rawset(L, 1);
    return 1;
}
} // namespace

class FlightScript
{
    struct Program
    {
        std::string source;
        LuaEngine engine;

        explicit Program(const std::string& code) : source(code)
        {
            // 元のチャンクとして構文を確認してから関数化し、行番号を維持する。
            if (auto error = LuaEngine::CheckSyntax(source); !error.empty())
            {
                throw std::runtime_error(error);
            }
            engine.mModule = true;
            if (!engine.LoadSource("return function(_ENV, ...) " + source + "\nend", "projectile"))
            {
                throw std::runtime_error(engine.LastError());
            }
            auto* L = engine.mState.get();
            // 個体が _G を消しても共有グローバルに戻れないようにする。
            lua_pushnil(L);
            lua_setglobal(L, "_G");
            // 文字列のメタテーブル経由で VM 共通の string を変更させない。
            lua_pushliteral(L, "");
            lua_getmetatable(L, -1);
            lua_pushboolean(L, false);
            lua_setfield(L, -2, "__metatable");
            lua_pop(L, 2);
            lua_newtable(L);
            lua_pushcfunction(L, LookupGlobal);
            lua_setfield(L, -2, "__index");
            lua_pushboolean(L, false);
            lua_setfield(L, -2, "__metatable");
            // スタック 1 は生成関数、2 は環境のメタテーブル。
        }
    };

    std::shared_ptr<Program> program;
    int self;
    int tick;

public:
    explicit FlightScript(const std::string& source)
    {
        // 連続生成中の同一ソースだけを再利用する。最後の弾が消えたら VM も解放する。
        static thread_local std::weak_ptr<Program> recent;
        program = recent.lock();
        if (!program || program->source != source)
        {
            program = std::make_shared<Program>(source);
            recent = program;
        }
        auto& engine = program->engine;
        auto* L = engine.mState.get();
        lua_pushvalue(L, 1);
        lua_createtable(L, 0, 1);
        lua_pushvalue(L, -1);
        lua_setfield(L, -2, "_G");
        lua_pushvalue(L, 2);
        lua_setmetatable(L, -2);
        if (!engine.Run(L, 1, 1))
        {
            throw std::runtime_error(engine.LastError());
        }
        if (!lua_istable(L, -1))
        {
            lua_pop(L, 1);
            throw std::runtime_error("Projectile script must return a Behavior table");
        }
        lua_pushliteral(L, "onTick");
        if (lua_rawget(L, -2) != LUA_TFUNCTION)
        {
            lua_pop(L, 2);
            throw std::runtime_error("Projectile behavior requires onTick(self, ctx)");
        }
        tick = luaL_ref(L, LUA_REGISTRYINDEX);
        self = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    FlightScript(const FlightScript&) = delete;
    FlightScript& operator=(const FlightScript&) = delete;

    ~FlightScript()
    {
        auto* L = program->engine.mState.get();
        luaL_unref(L, LUA_REGISTRYINDEX, tick);
        luaL_unref(L, LUA_REGISTRYINDEX, self);
    }

    std::string Tick(const FlightContext& ctx)
    {
        auto& engine = program->engine;
        auto* state = engine.mState.get();
        lua_rawgeti(state, LUA_REGISTRYINDEX, tick);
        lua_rawgeti(state, LUA_REGISTRYINDEX, self);
        lua_createtable(state, 0, 3);
        lua_pushnumber(state, ctx.elapsed);
        lua_setfield(state, -2, "elapsed");
        lua_pushnumber(state, ctx.dt);
        lua_setfield(state, -2, "dt");
        lua_pushboolean(state, ctx.hasTarget);
        lua_setfield(state, -2, "hasTarget");
        if (!engine.Run(state, 2, ctx.orbit ? 3 : 1))
        {
            throw std::runtime_error(engine.LastError());
        }
        // グループは任意の第2・第3戻り値で角速度と上下速度を上書きする。
        if (ctx.orbit)
        {
            for (int index : {-2, -1})
            {
                if (lua_isnil(state, index))
                {
                    continue;
                }
                const auto value = static_cast<float>(lua_tonumber(state, index));
                if (lua_type(state, index) != LUA_TNUMBER || !std::isfinite(value))
                {
                    lua_pop(state, 3);
                    throw std::invalid_argument("Orbit rates must be finite numbers");
                }
                (index == -2 ? ctx.orbit->angularDegPerSec : ctx.orbit->verticalPerSec) = value;
            }
            lua_pop(state, 2);
        }
        std::string action = lua_type(state, -1) == LUA_TSTRING ? lua_tostring(state, -1) : "";
        lua_pop(state, 1);
        return action;
    }
};

ProjectileBehavior LuaProjectileBehavior(const std::string& source)
{
    return [script = std::make_shared<FlightScript>(source)](const FlightContext& ctx) {
        return script->Tick(ctx);
    };
}
} // namespace toy::kit
