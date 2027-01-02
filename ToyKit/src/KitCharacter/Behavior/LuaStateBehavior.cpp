#include "KitCharacter/Behavior/BehaviorContextAPI.h"
#include "KitCharacter/Behavior/CharacterBehavior.h"
#include "KitScript/LuaEngine.h"
#include "Input/InputSystem.h"
#include "../../KitScript/LuaCallback.h"
#include "../../KitScript/LuaSignal.h"
#include <array>
#include <cstdio>
#include <limits>

namespace toy::kit::runtime {

// One Lua state and module table per character/state. A borrowed handle is
// only valid for the callback generation in which it was issued.
class LuaStateBehavior final : public Behavior
{
    LuaEngine engine;
    std::filesystem::path file;
    std::string label;
    std::shared_ptr<const std::string> source;
    std::shared_ptr<const LuaModules> modules;
    bool failed{};
    std::string diagnostic;
    BehaviorContext* context{};
    const InputState* input{};
    lua_Integer generation{};
    struct Handle { LuaStateBehavior* owner; lua_Integer generation; };
    static constexpr const char* ContextType{"ToyKit.Context"};
    static constexpr const char* InputType{"ToyKit.Input"};
    static constexpr std::array hooks{"onEnter", "onSuspend", "onResume", "onExit", "onInput", "onTick"};

    static LuaStateBehavior& Get(lua_State* L, int slot = 1, const char* type = ContextType)
    {
        auto h = static_cast<Handle*>(luaL_checkudata(L, slot, type));
        if (!h->owner->context || h->generation != h->owner->generation)
        {
            luaL_error(L, "Expired %s", type);
        }
        return *h->owner;
    }
    static int GetInt(lua_State* L)
    {
        auto& ctx = *Get(L).context;
        luaL_checktype(L, 2, LUA_TSTRING);
        size_t size;
        const char* key = lua_tolstring(L, 2, &size);
        const auto value = ctx.GetInt(std::string(key, size));
        if (value)
        {
            lua_pushinteger(L, *value);
        }
        else
        {
            lua_pushnil(L);
        }
        return 1;
    }
    static int SetInt(lua_State* L)
    {
        auto& ctx = *Get(L).context;
        luaL_checktype(L, 2, LUA_TSTRING);
        size_t size;
        const char* key = lua_tolstring(L, 2, &size);
        const auto value = lua_tointeger(L, 3);
        if (!lua_isinteger(L, 3) || value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
        {
            return luaL_error(L, "Expected an int parameter value");
        }
        ctx.SetInt(std::string(key, size), static_cast<int>(value));
        return 0;
    }
    static int EmitSignal(lua_State* L)
    {
        auto& self = Get(L);
        return detail::EmitLuaSignal(L,[&](EventEmissionDesc emission) {
            self.context->EmitSignal(std::move(emission));
        });
    }
    static int EmitSignalSlot(lua_State* L)
    {
        Get(L).context->EmitSignalSlot(luaL_checkstring(L, 2));
        return 0;
    }

    static int HasSlot(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->HasSlot(luaL_checkstring(L, 2)));
        return 1;
    }

    template<bool Slot>
    static int Request(lua_State* L)
    {
        auto& self = Get(L);
        const char* name = luaL_checkstring(L, 2);
        // 引数の解釈にも割り当て後の Action 定義を使う。
        const char* id = Slot ? self.context->SlotAction(name).c_str() : name;
        const InputState* in = nullptr;
        WalkOffset offset;
        std::optional<LightSwitch> light;
        std::optional<MotionRequest> motion;
        std::optional<MoveToRequest> moveTo;
        std::optional<DodgeRequest> dodge;
        GuardRequest guard;
        WaitRequest wait;
        OrbitRequest orbit;
        const auto& actions = self.context->controller.actions;
        const auto found = actions.find(id);
        const auto argument = found == actions.end() ? ActionArgument::None : found->second.argument;
        if (argument == ActionArgument::Orbit && !lua_isnoneornil(L, 3))
        {
            luaL_checktype(L, 3, LUA_TTABLE);
            lua_pushnil(L);
            while (lua_next(L, 3))
            {
                if (lua_type(L, -2) != LUA_TSTRING)
                {
                    return luaL_error(L, "Orbit requires named fields");
                }
                const std::string_view key(lua_tostring(L, -2), lua_rawlen(L, -2));
                const float value = static_cast<float>(lua_tonumber(L, -1));
                if (key == "reverse" && lua_isboolean(L, -1))
                {
                    orbit.reverse = lua_toboolean(L, -1);
                }
                else if (lua_type(L, -1) != LUA_TNUMBER)
                {
                    return luaL_error(L, "Invalid Orbit field type");
                }
                else if (key == "duration")
                {
                    orbit.duration = value;
                }
                else if (key == "speed")
                {
                    orbit.speed = value;
                }
                else if (key == "side" && (value == 1 || value == -1))
                {
                    orbit.side = static_cast<int>(value);
                }
                else if (key == "radius")
                {
                    orbit.radius = value;
                }
                else
                {
                    return luaL_error(L, "Invalid Orbit field");
                }
                lua_pop(L, 1);
            }
        }
        else if ((argument == ActionArgument::Guard || argument == ActionArgument::Wait) && !lua_isnoneornil(L, 3))
        {
            luaL_checktype(L, 3, LUA_TTABLE);
            lua_pushnil(L);
            while (lua_next(L, 3))
            {
                if (lua_type(L, -2) != LUA_TSTRING ||
                    std::string_view(lua_tostring(L, -2), lua_rawlen(L, -2)) != "duration" ||
                    lua_type(L, -1) != LUA_TNUMBER)
                {
                    return luaL_error(L, "%s accepts only a numeric duration", id);
                }
                const auto seconds = static_cast<float>(lua_tonumber(L, -1));
                if (argument == ActionArgument::Wait)
                {
                    wait.duration = seconds;
                }
                else
                {
                    guard.duration = seconds;
                }
                lua_pop(L, 1);
            }
        }
        else if (argument == ActionArgument::MoveTo || argument == ActionArgument::Dodge ||
                 (argument == ActionArgument::MoveToTarget && !lua_isnoneornil(L, 3)))
        {
            luaL_checktype(L, 3, LUA_TTABLE);
            MoveToRequest goal;
            float fallbackSide{};
            bool hasX{}, hasZ{};
            lua_pushnil(L);
            while (lua_next(L, 3))
            {
                if (lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TNUMBER)
                {
                    return luaL_error(L, "%s requires named numeric fields", id);
                }
                const std::string_view key(lua_tostring(L, -2), lua_rawlen(L, -2));
                const float value = static_cast<float>(lua_tonumber(L, -1));
                if (key == "x")
                {
                    goal.x = value;
                    hasX = true;
                }
                else if (key == "z")
                {
                    goal.z = value;
                    hasZ = true;
                }
                else if (argument == ActionArgument::Dodge && key == "fallbackSide")
                {
                    if (value != 0 && std::abs(value) != 1)
                    {
                        return luaL_error(L, "fallbackSide must be -1, 0 or 1");
                    }
                    fallbackSide = value;
                }
                else if (argument == ActionArgument::Dodge)
                {
                    return luaL_error(L, "%s unknown direction field: %s", id, lua_tostring(L, -2));
                }
                else if (key == "speed")
                {
                    goal.speed = value;
                }
                else if (key == "stopDistance")
                {
                    goal.stopDistance = value;
                }
                else if (key == "timeout")
                {
                    goal.timeout = value;
                }
                else
                {
                    return luaL_error(L, "%s unknown destination field: %s", id, lua_tostring(L, -2));
                }
                lua_pop(L, 1);
            }
            if (argument == ActionArgument::MoveToTarget && (hasX || hasZ))
            {
                return luaL_error(L, "%s uses the current target", id);
            }
            if (argument != ActionArgument::MoveToTarget && (!hasX || !hasZ))
            {
                return luaL_error(L, "%s requires x and z", id);
            }
            if (argument == ActionArgument::Dodge)
            {
                dodge = DodgeRequest{goal.x, goal.z, fallbackSide};
            }
            else
            {
                moveTo = goal;
            }
        }
        else if (argument == ActionArgument::Motion)
        {
            luaL_checktype(L, 3, LUA_TTABLE);
            lua_getfield(L, 3, "name");
            if (lua_type(L, -1) != LUA_TSTRING || !lua_rawlen(L, -1))
            {
                return luaL_error(L, "%s requires a non-empty string name", id);
            }
            // name をスタック上に残し、同期要求の間だけ参照する。
            motion.emplace();
            motion->name = std::string_view(lua_tostring(L, -1), lua_rawlen(L, -1));
            auto seconds = [&](const char* field, float fallback) {
                lua_getfield(L, 3, field);
                if (!lua_isnil(L, -1) && lua_type(L, -1) != LUA_TNUMBER)
                {
                    luaL_error(L, "%s requires numeric %s", id, field);
                }
                const float value = float(luaL_optnumber(L, -1, fallback));
                lua_pop(L, 1);
                return value;
            };
            motion->blendIn = seconds("blendIn", motion->blendIn);
            motion->blendOut = seconds("blendOut", motion->blendOut);
            lua_getfield(L, 3, "loop");
            if (!lua_isnil(L, -1) && !lua_isboolean(L, -1))
            {
                return luaL_error(L, "%s requires boolean loop", id);
            }
            motion->loop = lua_toboolean(L, -1);
        }
        else if (argument == ActionArgument::Light)
        {
            luaL_checktype(L, 3, LUA_TTABLE);
            lua_getfield(L, 3, "name");
            if (lua_type(L, -1) != LUA_TSTRING || !lua_rawlen(L, -1))
            {
                return luaL_error(L, "%s requires a non-empty string name", id);
            }
            // Request が戻るまで文字列を Lua スタックに残す。
            const std::string_view name(lua_tostring(L, -1), lua_rawlen(L, -1));
            lua_getfield(L, 3, "enabled");
            if (!lua_isboolean(L, -1))
            {
                return luaL_error(L, "%s requires boolean enabled", id);
            }
            light = LightSwitch{name, bool(lua_toboolean(L, -1))};
        }
        else if (argument == ActionArgument::Offset && lua_istable(L, 3))
        {
            auto field = [&](const char* key, float fallback) {
                lua_getfield(L, 3, key);
                float value = float(luaL_optnumber(L, -1, fallback));
                lua_pop(L, 1);
                return value;
            };
            offset = {field("x", 0), field("z", 0), field("speed", 2), field("stopDistance", -1)};
        }
        else if (found != actions.end() && !lua_isnoneornil(L, 3))
        {
            in = Get(L, 3, InputType).input;
        }
        const auto receipt = self.context->Request(id, in, offset, light, motion, moveTo, dodge, guard, wait, orbit);
        lua_pushstring(L, receipt.result == ActionResult::Started ? "Started" :
                          receipt.result == ActionResult::Unavailable ? "Unavailable" : "Rejected");
        if (receipt.handle)
        {
            lua_pushinteger(L, receipt.handle);
        }
        else
        {
            lua_pushnil(L);
        }
        return 2;
    }
    static int Status(lua_State* L)
    {
        auto& ctx = *Get(L).context;
        const auto run = ctx.Status(luaL_checkinteger(L, 2));
        lua_pushstring(L, StatusName(run.status));
        lua_pushnumber(L, run.elapsed);
        lua_pushstring(L, run.reason.c_str());
        return 3;
    }
    static int Cancel(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->Cancel(luaL_checkinteger(L, 2)));
        return 1;
    }
    template<bool pressed>
    static int ButtonQuery(lua_State* L)
    {
        static const auto names = [] {
            std::array<const char*, size_t(Button::Count) + 1> result{};
            for (size_t i = 0; i < size_t(Button::Count); ++i)
            {
                result[i] = InputName(Button(i));
            }
            return result;
        }();
        const auto* input = Get(L, 1, InputType).input;
        const auto button = Button(luaL_checkoption(L, 2, nullptr, names.data()));
        lua_pushboolean(L, pressed ? input->Pressed(button) : input->Down(button));
        return 1;
    }
    static int PushNumber(lua_State* L, std::optional<float> value)
    {
        if (value)
        {
            lua_pushnumber(L, *value);
        }
        else
        {
            lua_pushnil(L);
        }
        return 1;
    }
    static int Param(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        const auto* key = luaL_checkstring(L, 2);
        try
        {
            return PushNumber(L, ctx.Param(key));
        }
        catch (const std::out_of_range&) {}
        return luaL_error(L, "Unknown parameter %s", key);
    }
    static int Trait(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        const auto* key = luaL_checkstring(L, 2);
        try
        {
            return PushNumber(L, ctx.Trait(key));
        }
        catch (const std::out_of_range&) {}
        return luaL_error(L, "Unknown character trait %s", key);
    }
    static int Elapsed(lua_State* L)
    {
        lua_pushnumber(L, Get(L).context->Elapsed());
        return 1;
    }
    static int TargetId(lua_State* L)
    {
        lua_pushinteger(L, Get(L).context->TargetId());
        return 1;
    }
    static int TargetAttackId(lua_State* L)
    {
        lua_pushinteger(L, Get(L).context->TargetAttackId());
        return 1;
    }
    static int TargetAttacking(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->TargetAttacking());
        return 1;
    }
    static int TargetAttackActive(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->TargetAttackActive());
        return 1;
    }
    static int TargetFacingMe(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->TargetFacingMe());
        return 1;
    }
    static int GuardSucceeded(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->GuardSucceeded(luaL_checkinteger(L, 2)));
        return 1;
    }
    static int Distance(lua_State* L)
    {
        return PushNumber(L, Get(L).context->Distance());
    }
    static int TargetHomeDistance(lua_State* L)
    {
        return PushNumber(L, Get(L).context->TargetHomeDistance());
    }
    static int OffsetDistance(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        const float x = float(luaL_optnumber(L, 2, 0));
        const float z = float(luaL_optnumber(L, 3, 0));
        return PushNumber(L, ctx.OffsetDistance(x, z));
    }
    static int HasTarget(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->HasTarget());
        return 1;
    }
    static int CanSee(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->CanSee());
        return 1;
    }
    static int Actions(lua_State* L)
    {
        const auto& allowed = Get(L).context->Actions();
        lua_newtable(L);
        int index = 0;
        for (const auto& id : allowed)
        {
            lua_pushstring(L, id.c_str());
            lua_rawseti(L, -2, ++index);
        }
        return 1;
    }
    static int Describe(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        const auto id = luaL_checkstring(L, 2);
        const auto* spec = ctx.Describe(id);
        if (!spec)
        {
            return 0;
        }
        lua_newtable(L);
        lua_pushstring(L, spec->description.c_str());
        lua_setfield(L, -2, "description");
        lua_pushboolean(L, spec->requiresInput);
        lua_setfield(L, -2, "requiresInput");
        lua_pushboolean(L, spec->Ongoing());
        lua_setfield(L, -2, "ongoing");
        lua_pushinteger(L, spec->policy.priority);
        lua_setfield(L, -2, "priority");
        lua_newtable(L);
        int index = 0;
        for (const auto& channel : spec->policy.channels)
        {
            lua_pushstring(L, channel.c_str());
            lua_rawseti(L, -2, ++index);
        }
        lua_setfield(L, -2, "channels");
        return 1;
    }
    struct Binding
    {
        BehaviorContextMethod method;
        lua_CFunction callback;
    };

    static constexpr Binding bindings[]{
        {{"request", "id, input", R"(---@param id ActionId
---@param input? InputState|{duration?:number}|{x:number,z:number,fallbackSide?:number}|{x:number,z:number,speed?:number,stopDistance?:number,timeout?:number}|{x?:number,z?:number,speed?:number,stopDistance?:number}|{name:string,enabled:boolean}|{name:string,blendIn?:number,blendOut?:number,loop?:boolean}
---@return ActionResult
---@return integer? handle
)"}, detail::LuaCallback<Request<false>>},
        {{"requestSlot", "name, input", R"(---@param name string
---@param input? InputState|{duration?:number}|{x:number,z:number,fallbackSide?:number}|{x:number,z:number,speed?:number,stopDistance?:number,timeout?:number}|{x?:number,z?:number,speed?:number,stopDistance?:number}|{name:string,enabled:boolean}|{name:string,blendIn?:number,blendOut?:number,loop?:boolean}
---@return ActionResult
---@return integer? handle
)"}, detail::LuaCallback<Request<true>>},
        {{"hasSlot", "name", R"(---@param name string
---@return boolean
)"}, detail::LuaCallback<HasSlot>},
        {{"emitSignalSlot", "name", R"(---@param name string
)"}, detail::LuaCallback<EmitSignalSlot>},
        {{"emitSignal", "name, scope, payload", R"(---Notify this Agent, the scene, the current target or all Agents in the scene.
---@param name string
---@param scope? 'Self'|'Scene'|'Phase'|'Game'|'Target'|'Broadcast'
---@param payload? table<string,boolean|number|string>
)"}, detail::LuaCallback<EmitSignal>},
        {{"status", "handle", R"(---@param handle integer
---@return 'Running'|'Suspended'|'Completed'|'Cancelled'|'Failed'|'Unknown' status
---@return number elapsed
---@return string reason
)"}, detail::LuaCallback<Status>},
        {{"cancel", "handle", R"(---@param handle integer
---@return boolean
)"}, detail::LuaCallback<Cancel>},
        {{"elapsed", "", R"(---@return number
)"}, detail::LuaCallback<Elapsed>},
        {{"param", "key", R"(---@param key string
---@return number
)"}, detail::LuaCallback<Param>},
        {{"getInt", "key", R"(---@param key string
---@return integer?
)"}, detail::LuaCallback<GetInt>},
        {{"setInt", "key, value", R"(---@param key string
---@param value integer
)"}, detail::LuaCallback<SetInt>},
        {{"trait", "key", R"(---@param key string
---@return number? # healthRatio is nil without HP
)"}, detail::LuaCallback<Trait>},
        {{"targetId", "", R"(---@return integer
)"}, detail::LuaCallback<TargetId>},
        {{"targetAttackId", "", R"(---@return integer
)"}, detail::LuaCallback<TargetAttackId>},
        {{"targetAttacking", "", R"(---@return boolean
)"}, detail::LuaCallback<TargetAttacking>},
        {{"targetAttackActive", "", R"(---@return boolean
)"}, detail::LuaCallback<TargetAttackActive>},
        {{"targetFacingMe", "", R"(---@return boolean
)"}, detail::LuaCallback<TargetFacingMe>},
        {{"guardSucceeded", "handle", R"(---@param handle integer
---@return boolean
)"}, detail::LuaCallback<GuardSucceeded>},
        {{"distance", "", R"(---@return number? distanceXZ
)"}, detail::LuaCallback<Distance>},
        {{"targetHomeDistance", "", R"(---@return number? targetDistanceFromHomeXZ
)"}, detail::LuaCallback<TargetHomeDistance>},
        {{"offsetDistance", "x, z", R"(---@param x? number
---@param z? number
---@return number distanceFromHomeOffset
)"}, detail::LuaCallback<OffsetDistance>},
        {{"hasTarget", "", R"(---@return boolean
)"}, detail::LuaCallback<HasTarget>},
        {{"canSee", "", R"(---@return boolean
)"}, detail::LuaCallback<CanSee>},
        {{"actions", "", R"(---@return ActionId[]
)"}, detail::LuaCallback<Actions>},
        {{"describe", "id", R"(---@param id ActionId
---@return {description:string,requiresInput:boolean,ongoing:boolean,channels:string[],priority:integer}?
)"}, detail::LuaCallback<Describe>},
    };
    friend std::span<const BehaviorContextMethod> BehaviorContextMethods();

    static void Register(lua_State* L, const char* type, const luaL_Reg* methods)
    {
        luaL_newmetatable(L, type);
        lua_pushboolean(L, false);
        lua_setfield(L, -2, "__metatable");
        lua_newtable(L);
        luaL_setfuncs(L, methods, 0);
        lua_setfield(L, -2, "__index");
        lua_pop(L, 1);
    }
    void Push(lua_State* L, const char* type)
    {
        auto h = static_cast<Handle*>(lua_newuserdatauv(L, sizeof(Handle), 0));
        *h = {this, generation};
        luaL_setmetatable(L, type);
    }
    void Invoke(BehaviorContext& ctx, int hook, const InputState* in = nullptr, float dt = 0)
    {
        if (failed)
        {
            return;
        }
        auto L = engine.mState.get();
        if (lua_getfield(L, 1, hooks[hook]) == LUA_TNIL)
        {
            lua_pop(L, 1);
            return;
        }
        ++generation;
        context = &ctx;
        input = in;
        lua_pushvalue(L, 1);
        Push(L, ContextType);
        if (in)
        {
            Push(L, InputType);
        }
        if (hook == 5)
        {
            lua_pushnumber(L, dt);
        }
        failed = !engine.Run(L, hook >= 4 ? 3 : 2);
        context = nullptr;
        input = nullptr;
        if (failed)
        {
            diagnostic = label + " " + file.string() + " " + hooks[hook] + ": " + engine.LastError();
            std::fprintf(stderr, "%s\n", diagnostic.c_str());
        }
    }
public:
    LuaStateBehavior(std::filesystem::path path, std::string name, std::shared_ptr<const std::string> text,
                     std::shared_ptr<const LuaModules> dependencies)
        : file(std::move(path)), label(std::move(name)), source(std::move(text)), modules(std::move(dependencies))
    {
        if (!source)
        {
            throw std::invalid_argument("Missing Lua behavior source");
        }
    }
    std::string PrepareEnter() override
    {
        engine.mModule = true;
        if (!engine.LoadSource(*source, file.generic_string(), modules))
        {
            return engine.LastError();
        }
        auto L = engine.mState.get();
        if (!lua_istable(L, 1))
        {
            return file.string() + " must return a table";
        }
        lua_pushnil(L);
        while (lua_next(L, 1))
        {
            if (lua_type(L, -2) != LUA_TSTRING)
            {
                return file.string() + ": invalid key";
            }
            std::string key = lua_tostring(L, -2);
            if (key.starts_with("on") && (!lua_isfunction(L, -1) || std::ranges::find(hooks, key) == hooks.end()))
            {
                return file.string() + ": invalid callback " + key;
            }
            lua_pop(L, 1);
        }
        using toy::kit::detail::LuaCallback;
        static constexpr auto methods = [] {
            std::array<luaL_Reg, std::size(bindings)+1> result{};
            for (size_t i = 0; i < std::size(bindings); ++i)
            {
                result[i] = {bindings[i].method.name, bindings[i].callback};
            }
            return result;
        }();
        static const luaL_Reg inputs[]{
            {"pressed", LuaCallback<ButtonQuery<true>>},
            {"down", LuaCallback<ButtonQuery<false>>},
            {nullptr, nullptr}};
        Register(L, ContextType, methods.data());
        Register(L, InputType, inputs);
        return {};
    }
    void CaptureConsole(LuaLog* console) override { engine.mConsole = console; }
    std::vector<std::string> InspectSelf() const override
    {
        auto L = engine.mState.get();
        std::vector<std::string> result;
        if (!L)
        {
            return result;
        }
        const int top = lua_gettop(L);
        lua_pushnil(L);
        for (int i = 0; i < 128 && lua_next(L, 1); ++i, lua_pop(L, 1))
        {
            if (lua_type(L, -2) != LUA_TSTRING)
            {
                continue;
            }
            std::string value;
            switch (lua_type(L, -1))
            {
                case LUA_TBOOLEAN: value = lua_toboolean(L, -1) ? "true" : "false"; break;
                case LUA_TNUMBER: value = std::to_string(lua_tonumber(L, -1)); break;
                case LUA_TSTRING: value = std::string_view(lua_tostring(L, -1)).substr(0, 256); break;
                default: continue;
            }
            result.push_back(std::string(lua_tostring(L, -2), std::min<size_t>(lua_rawlen(L, -2), 96)) + " = " + value);
        }
        lua_settop(L, top);
        std::ranges::sort(result);
        return result;
    }
    std::string Diagnostic() const override { return diagnostic; }
    void Lifecycle(BehaviorContext& ctx, Phase phase) override
    {
        if (phase == Phase::Enter)
        {
            failed = false;
            diagnostic.clear();
        }
        Invoke(ctx, int(phase));
    }
    void Input(BehaviorContext& ctx, const InputState& state) override { Invoke(ctx, 4, &state); }
    void Tick(BehaviorContext& ctx, float dt) override { Invoke(ctx, 5, nullptr, dt); }
};

std::span<const BehaviorContextMethod> BehaviorContextMethods()
{
    static constexpr auto methods = [] {
        std::array<BehaviorContextMethod, std::size(LuaStateBehavior::bindings)> result{};
        for (size_t i = 0; i < result.size(); ++i)
        {
            result[i] = LuaStateBehavior::bindings[i].method;
        }
        return result;
    }();
    return methods;
}

std::unique_ptr<Behavior> MakeLuaStateBehavior(const std::filesystem::path& path, std::string label,
                                               std::shared_ptr<const std::string> source,
                                               std::shared_ptr<const LuaModules> dependencies)
{
    return std::make_unique<LuaStateBehavior>(path, std::move(label), std::move(source), std::move(dependencies));
}
} // namespace toy::kit::runtime
