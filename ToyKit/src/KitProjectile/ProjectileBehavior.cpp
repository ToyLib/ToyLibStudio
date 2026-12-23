#include "KitProjectile/ProjectileBehavior.h"
#include "KitScript/LuaEngine.h"
#include <lua.hpp>
#include <cmath>
#include <stdexcept>

namespace toy::kit {

class FlightScript
{
    LuaEngine engine;

public:
    explicit FlightScript(const std::string& source)
    {
        engine.mModule = true;
        if (!engine.LoadSource(source, "projectile"))
            throw std::runtime_error(engine.LastError());
        auto* state = engine.mState.get();
        if (!lua_istable(state, 1))
            throw std::runtime_error("Projectile script must return a Behavior table");
        lua_pushliteral(state, "onTick");
        if (lua_rawget(state, 1) != LUA_TFUNCTION)
            throw std::runtime_error("Projectile behavior requires onTick(self, ctx)");
    }

    std::string Tick(const FlightContext& ctx)
    {
        auto* state = engine.mState.get();
        lua_pushvalue(state, 2);
        lua_pushvalue(state, 1);
        lua_createtable(state, 0, 3);
        lua_pushnumber(state, ctx.elapsed);
        lua_setfield(state, -2, "elapsed");
        lua_pushnumber(state, ctx.dt);
        lua_setfield(state, -2, "dt");
        lua_pushboolean(state, ctx.hasTarget);
        lua_setfield(state, -2, "hasTarget");
        if (!engine.Run(state, 2, ctx.orbit ? 3 : 1))
            throw std::runtime_error(engine.LastError());
        // グループは任意の第2・第3戻り値で角速度と上下速度を上書きする。
        if (ctx.orbit)
        {
            for (int index : {-2, -1})
            {
                if (lua_isnil(state, index)) continue;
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
