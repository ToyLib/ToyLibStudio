#include "TestSupport.h"
#include "KitScript/LuaEngine.h"

namespace tests {

void RunLuaEngineTests()
{
    using toy::kit::LuaEngine;
    const auto path = std::filesystem::path(__FILE__).parent_path().parent_path()
                    / "fixtures" / "LuaEngine.lua";
    LuaEngine utilities;
    utilities.SetStandardRoot(path.parent_path().parent_path().parent_path() / "ToyKit/Assets");
    CHECK(utilities.LoadSource(R"lua(
        local Timer = require("ToyKit.Utilities.Timer")
        local Cooldown = require("ToyKit.Utilities.Cooldown")
        local Random = require("ToyKit.Utilities.Random")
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
    CHECK(!utilities.LoadSource("require('ToyKit.Utilities.../Timer')"));
    CHECK(!utilities.LoadSource("require('ToyKit.Utilities.Timer.lua')"));
    CHECK(!utilities.LoadSource("require('ToyKit.Other.Timer')"));
    CHECK(!utilities.LoadSource("require('Timer')"));
    CHECK(!utilities.LoadSource("require('ToyKit.Utilities.Missing')"));
    CHECK(utilities.LastError().find("ToyKit.Utilities.Missing") != std::string::npos);

    LuaEngine engine;
    CHECK(!engine.Call("update"));
    CHECK(!engine.LoadFile(path.string() + ".missing"));
    CHECK(engine.LoadFile(path));
    CHECK(engine.Call("update", 0.25));
    CHECK(engine.Call("check"));

    CHECK(!engine.Call("traversal"));
    CHECK(engine.LastError().find("invalid module name") != std::string::npos);
    CHECK(!engine.Call("cycle"));
    CHECK(engine.LastError().find("circular require") != std::string::npos);
    CHECK(!engine.Call("missing"));
    CHECK(engine.LastError().find("NoSuchModule") != std::string::npos);

    LuaEngine other;
    CHECK(other.LoadFile(path));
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
