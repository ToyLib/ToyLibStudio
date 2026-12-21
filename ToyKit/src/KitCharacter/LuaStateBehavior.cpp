#include "KitCharacter/CharacterBehavior.h"
#include "KitScript/LuaEngine.h"
#include "Input/InputSystem.h"
#include "KitGameplay/MovementUtil.h"
#include <lua.hpp>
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
    std::optional<std::string> source;
    bool failed = false;
    std::string diagnostic;
    BehaviorContext* context = nullptr;
    const InputState* input = nullptr;
    lua_Integer generation = 0;
    struct Handle { LuaStateBehavior* owner; lua_Integer generation; };
    static constexpr const char* ContextType = "ToyKit.Context";
    static constexpr const char* InputType = "ToyKit.Input";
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
        auto& body = Get(L).context->body;
        luaL_checktype(L, 2, LUA_TSTRING);
        size_t size;
        const char* key = lua_tolstring(L, 2, &size);
        const auto value = body.GetInt(std::string(key, size));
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
        auto& body = Get(L).context->body;
        luaL_checktype(L, 2, LUA_TSTRING);
        size_t size;
        const char* key = lua_tolstring(L, 2, &size);
        const auto value = lua_tointeger(L, 3);
        if (!lua_isinteger(L, 3) || value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
        {
            return luaL_error(L, "Expected an int parameter value");
        }
        body.SetInt(std::string(key, size), static_cast<int>(value));
        return 0;
    }
    static int Emit(lua_State* L)
    {
        auto& self = Get(L);
        size_t length = 0;
        const char* text = luaL_checklstring(L, 2, &length);
        const std::string_view name(text, length);
        if (lua_gettop(L) > 3 || !ValidEvent(name))
        {
            return luaL_error(L, "Invalid Behavior event");
        }
        size_t size = 0;
        const char* target = luaL_optlstring(L, 3, "Self", &size);
        const std::string_view destination(target, size);
        EventTarget route;
        if (destination == "Self")
        {
            route = EventTarget::Self;
        }
        else if (destination == "Scene")
        {
            route = EventTarget::Scene;
        }
        else if (destination == "Target")
        {
            route = EventTarget::Target;
        }
        else if (destination == "Broadcast")
        {
            route = EventTarget::Broadcast;
        }
        else
        {
            return luaL_error(L, "Event target must be Self, Scene, Target or Broadcast");
        }
        self.context->Emit(name, route);
        return 0;
    }
    static int Request(lua_State* L)
    {
        auto& self = Get(L);
        const char* id = luaL_checkstring(L, 2);
        const InputState* in = nullptr;
        WalkOffset offset;
        if (lua_istable(L, 3))
        {
            auto field = [&](const char* key, float fallback) {
                lua_getfield(L, 3, key);
                float value = float(luaL_optnumber(L, -1, fallback));
                lua_pop(L, 1);
                return value;
            };
            offset = {field("x", 0), field("z", 0), field("speed", 2), field("stopDistance", -1)};
        }
        else if (!lua_isnoneornil(L, 3))
        {
            in = Get(L, 3, InputType).input;
        }
        ActionReceipt receipt{};
        bool failed = false;
        try
        {
            receipt = self.context->Start(id, in, offset);
        }
        catch (const std::exception&)
        {
            failed = true;
        }
        if (failed)
        {
            return luaL_error(L, "Action failed");
        }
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
        const auto run = ctx.controller.Find(luaL_checkinteger(L, 2), ctx.owner);
        lua_pushstring(L, run ? StatusName(run->status) : "Unknown");
        lua_pushnumber(L, run ? run->elapsed : 0);
        lua_pushstring(L, run ? run->reason.c_str() : "");
        return 3;
    }
    static int Cancel(lua_State* L)
    {
        lua_pushboolean(L, Get(L).context->Cancel(luaL_checkinteger(L, 2)));
        return 1;
    }
    template<auto query>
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
        lua_pushboolean(L, (input->*query)(button));
        return 1;
    }
    static int Param(lua_State* L)
    {
        const auto& args = Get(L).context->parameters;
        auto id = luaL_checkstring(L, 2);
        auto it = args.find(id);
        if (it == args.end())
        {
            return luaL_error(L, "Unknown parameter %s", id);
        }
        lua_pushnumber(L, it->second);
        return 1;
    }
    static int Trait(lua_State* L)
    {
        const auto& traits = Get(L).context->traits;
        const auto* key = luaL_checkstring(L, 2);
        const auto it = traits.find(key);
        if (it == traits.end())
        {
            if (std::string_view(key) == "healthRatio")
            {
                lua_pushnil(L);
                return 1;
            }
            return luaL_error(L, "Unknown character trait %s", key);
        }
        lua_pushnumber(L, it->second);
        return 1;
    }
    template<bool FromHome>
    static int Distance(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        auto* target = ctx.target.Resolve();
        if (!target || !target->IsActive() || target->IsDefeated())
        {
            lua_pushnil(L);
        }
        else
        {
            lua_pushnumber(L, FromHome ? GetDistanceXZ(*target, ctx.home)
                                       : GetDistanceXZ(ctx.body, target->GetPosition()));
        }
        return 1;
    }
    static int OffsetDistance(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        const auto goal = ctx.home + Vector3(float(luaL_optnumber(L, 2, 0)), 0, float(luaL_optnumber(L, 3, 0)));
        lua_pushnumber(L, GetDistanceXZ(ctx.body, goal));
        return 1;
    }
    static int Visible(lua_State* L)
    {
        const auto& ctx = *Get(L).context;
        auto* target = ctx.target.Resolve();
        lua_pushboolean(L, target && target->IsActive() && !target->IsDefeated() && ctx.body.CanSee(*target));
        return 1;
    }
    static int Actions(lua_State* L)
    {
        const auto& allowed = Get(L).context->allowed;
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
        if (std::ranges::find(ctx.allowed, id) == ctx.allowed.end())
        {
            return 0;
        }
        const auto& spec = ctx.controller.actions.at(id);
        lua_newtable(L);
        lua_pushstring(L, spec.description.c_str());
        lua_setfield(L, -2, "description");
        lua_pushboolean(L, spec.requiresInput);
        lua_setfield(L, -2, "requiresInput");
        lua_pushboolean(L, spec.Ongoing());
        lua_setfield(L, -2, "ongoing");
        lua_pushinteger(L, spec.policy.priority);
        lua_setfield(L, -2, "priority");
        lua_newtable(L);
        int index = 0;
        for (const auto& channel : spec.policy.channels)
        {
            lua_pushstring(L, channel.c_str());
            lua_rawseti(L, -2, ++index);
        }
        lua_setfield(L, -2, "channels");
        return 1;
    }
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
    LuaStateBehavior(std::filesystem::path path, std::string name, std::optional<std::string> text,
                     const std::filesystem::path& standardRoot)
        : file(std::move(path)), label(std::move(name)), source(std::move(text))
    {
        engine.SetStandardRoot(standardRoot);
    }
    std::string PrepareEnter() override
    {
        engine.mModule = true;
        const auto root = std::filesystem::absolute(file).parent_path();
        if (!(source ? engine.Load(*source, file.generic_string(), &root) : engine.LoadFile(file)))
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
        static const luaL_Reg methods[]{{"emit", Emit}, {"request", Request}, {"status", Status}, {"cancel", Cancel}, {"param", Param}, {"actions", Actions},
            {"getInt", GetInt}, {"setInt", SetInt},
            {"trait", Trait}, {"distance", Distance<false>}, {"targetHomeDistance", Distance<true>},
            {"canSee", Visible}, {"offsetDistance", OffsetDistance},
            {"describe", Describe}, {"elapsed", [](lua_State* s) {
                lua_pushnumber(s, Get(s).context->Elapsed()); return 1;
            }}, {nullptr, nullptr}};
        static const luaL_Reg inputs[]{
            {"pressed", ButtonQuery<&InputState::Pressed>},
            {"down", ButtonQuery<&InputState::Down>},
            {nullptr, nullptr}};
        Register(L, ContextType, methods);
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

std::unique_ptr<Behavior> MakeLuaStateBehavior(const std::filesystem::path& path, std::string label,
                                               std::optional<std::string> source,
                                               const std::filesystem::path& standardRoot)
{
    return std::make_unique<LuaStateBehavior>(path, std::move(label), std::move(source), standardRoot);
}
} // namespace toy::kit::runtime
