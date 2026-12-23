#include "KitProjectile/ProjectileBehavior.h"
#include "KitScript/LuaEngine.h"
#include <lua.hpp>
#include <stdexcept>

namespace toy::kit {

class FlightScript
{
    LuaEngine engine;

public:
    explicit FlightScript(const std::string& source)
    {
        if (!engine.LoadSource(source, "projectile"))
            throw std::runtime_error(engine.LastError());
        auto* state = engine.mState.get();
        if (lua_getglobal(state, "onTick") != LUA_TFUNCTION)
            throw std::runtime_error("Projectile behavior requires onTick(elapsed, dt, hasTarget)");
        // 関数をスタックの先頭に保持し、更新時に複製する。
    }

    std::string Tick(const FlightContext& ctx)
    {
        auto* state = engine.mState.get();
        lua_pushvalue(state, 1);
        lua_pushnumber(state, ctx.elapsed);
        lua_pushnumber(state, ctx.dt);
        lua_pushboolean(state, ctx.hasTarget);
        if (!engine.Run(state, 3, 1))
            throw std::runtime_error(engine.LastError());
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
