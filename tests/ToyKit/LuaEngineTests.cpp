#include "TestSupport.h"
#include "KitScript/LuaEngine.h"
#include "KitCharacter/Asset/CharacterResolver.h"
#include "../../ToyKit/src/KitScript/LuaCallback.h"
#include <stdexcept>

namespace tests {

namespace {
int ThrowFromCallback(lua_State* state)
{
    if (lua_toboolean(state, 1))
        throw std::runtime_error("probe 100% failed");
    throw 42;
}

void CheckCallbackBoundary()
{
    std::unique_ptr<lua_State, decltype(&lua_close)> vm(luaL_newstate(), lua_close);
    auto* state = vm.get();
    CHECK(state);
    for (bool standard : {true, false})
    {
        lua_pushcfunction(state, toy::kit::detail::LuaCallback<ThrowFromCallback>);
        lua_pushboolean(state, standard);
        CHECK(lua_pcall(state, 1, 0, 0) == LUA_ERRRUN);
        CHECK(lua_gettop(state) == 1 && lua_isstring(state, -1));
        const std::string message = lua_tostring(state, -1);
        CHECK(message.find(standard ? "probe 100% failed" : "unknown exception") != std::string::npos);
        lua_pop(state, 1);

        // エラー後も同じ VM でスクリプトを実行でき、スタックに残骸がない。
        CHECK(luaL_loadstring(state, "return 6 * 7") == LUA_OK);
        CHECK(lua_pcall(state, 0, 1, 0) == LUA_OK);
        CHECK(lua_gettop(state) == 1 && lua_tointeger(state, -1) == 42);
        lua_pop(state, 1);
    }
}
} // namespace

void RunLuaEngineTests()
{
    CheckCallbackBoundary();
    using toy::kit::LuaEngine;
    const auto path = std::filesystem::path(__FILE__).parent_path().parent_path()
                    / "fixtures" / "LuaEngine.lua";
    LuaEngine utilities;
    toy::kit::runtime::CharacterDefinitions definitions;
    const auto standard = definitions.Modules({}, path.parent_path().parent_path().parent_path() / "ToyKit/Assets/Scripts/Utilities");
    auto load = [&](std::string_view script) { return utilities.LoadSource(script, "Utilities", standard); };
    CHECK(load(R"lua(
        local Timer = require("ToyKit.Utilities.Timer")
        local Cooldown = require("ToyKit.Utilities.Cooldown")
        local Random = require("ToyKit.Utilities.Random")
        local Flight = require("ToyKit.Utilities.Flight")
        assert(Flight.Grounded == 0 and Flight.Adjusting == 1 and Flight.AtAltitude == 2 and Flight.Descending == 3)
        local Distance = require("ToyKit.Utilities.Distance")
        local Wait = require("ToyKit.Utilities.ActionWait")
        assert(Timer == require("ToyKit.Utilities.Timer") and Cooldown.update == Timer.update)
        local a, b = Timer.new(1), Timer.new()
        assert(Timer.ready(b) and not Timer.ready(a))
        assert(not Timer.update(a, -2) and a.remaining == 1)
        assert(Timer.update(a, 2) and not Timer.update(a, 1))
        assert(Cooldown.tryStart(b, 1) and not Cooldown.tryStart(b, 3))
        assert(Cooldown.update(b, 1) and Cooldown.ready(b))
        assert(not Random.chance(0) and Random.chance(1) and Random.range(3, 3) == 3)
        local x, z = Random.circle(4)
        assert(math.abs(x*x + z*z - 16) < 0.0001 and math.abs(Random.side()) == 1)
        assert(not Distance.within(nil, 3) and not Distance.within(-1, 3))
        assert(Distance.within(3, 3) and Distance.band(3, 3, 6) == "inside")
        assert(Distance.band(2, 3, 6) == "near" and Distance.band(7, 3, 6) == "far")
        assert(Distance.following(3, true, 4, 2) and not Distance.following(3, false, 4, 2))
        local ctx = {status = function(_, id) return id, 1, "reason" end}
        assert(Wait.poll(ctx, "Running") and Wait.poll(ctx, "Suspended") and not Wait.poll(ctx, nil))
        for _, key in ipairs({"Completed", "Failed", "Cancelled", "Unknown"}) do
            local busy, status, elapsed, reason = Wait.poll(ctx, key)
            assert(not busy and status == key and elapsed == 1 and reason == "reason")
        end
    )lua"));
    CHECK(!load("require('ToyKit.Utilities.../Timer')"));
    CHECK(!load("require('ToyKit.Utilities.Timer.lua')"));
    CHECK(!load("require('ToyKit.Other.Timer')"));
    CHECK(!load("require('Timer')"));
    CHECK(!load("require('ToyKit.Utilities.Missing')"));
    CHECK(utilities.LastError().find("ToyKit.Utilities.Missing") != std::string::npos);

    // 最後の外部参照を解放し、失敗した再読み込み後に初めて require する。
    LuaEngine delayed;
    {
        auto modules = std::make_shared<toy::kit::LuaModules>();
        modules->sources["Late"] = {"@Late.lua", std::make_shared<const std::string>("return {ok=true}")};
        CHECK(delayed.LoadSource("function run() assert(require('La' .. 'te').ok) end", "delayed", modules));
    }
    CHECK(!delayed.LoadSource("require('Absent')", "failed", standard));
    CHECK(delayed.Call("run"));

    LuaEngine engine;
    CHECK(!engine.Call("update"));
    const auto local = definitions.Modules(path.parent_path(), {});
    const auto& entry = *local->sources.at("LuaEngine").source;
    CHECK(engine.LoadSource(entry, path.string(), local));
    CHECK(engine.Call("update", 0.25));
    CHECK(engine.Call("check"));

    CHECK(!engine.Call("traversal"));
    CHECK(engine.LastError().find("invalid module name") != std::string::npos);
    CHECK(!engine.Call("cycle"));
    CHECK(engine.LastError().find("circular require") != std::string::npos);
    CHECK(!engine.Call("missing"));
    CHECK(engine.LastError().find("NoSuchModule") != std::string::npos);

    LuaEngine other;
    CHECK(other.LoadSource(entry, path.string(), local));
    CHECK(!other.Call("check"));
    CHECK(other.LastError().find("LuaEngine.lua:") != std::string::npos);
    CHECK(engine.Call("check"));

    CHECK(!engine.LoadSource("function bad(", "broken.lua"));
    CHECK(engine.LastError().find("broken.lua:") != std::string::npos);
    CHECK(!engine.LoadSource("while true do end"));
    CHECK(engine.LastError().find("instruction limit") != std::string::npos);
    CHECK(engine.Call("check"));
    CHECK(engine.LastError().empty());

    CHECK(engine.LoadSource(R"(
        assert(io == nil and os == nil and debug == nil and package == nil)
        assert(load == nil and dofile == nil and loadfile == nil and require == nil)
        assert(coroutine == nil and pcall == nil and xpcall == nil)
        assert(math.floor(1.5) == 1 and utf8.len("abc") == 3)
        assert(string.upper(table.concat({"a", "b"})) == "AB")
        function loop() while true do end end
        function fail() error({}) end
        function ok() return 42 end
    )"));
    CHECK(!engine.Call("check"));
    CHECK(!engine.Call("loop"));
    CHECK(engine.LastError().find("instruction limit") != std::string::npos);
    CHECK(!engine.Call("fail"));
    CHECK(engine.Call("ok"));
    CHECK(engine.LastError().empty());
}

} // namespace tests
