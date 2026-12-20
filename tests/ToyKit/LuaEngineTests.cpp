#include "TestSupport.h"
#include "KitScript/LuaEngine.h"

namespace tests {

void RunLuaEngineTests()
{
    using toy::kit::LuaEngine;
    const auto path = std::filesystem::path(__FILE__).parent_path().parent_path()
                    / "fixtures" / "LuaEngine.lua";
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
