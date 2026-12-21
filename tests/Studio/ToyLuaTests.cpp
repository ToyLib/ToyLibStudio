#include "ToyLua/Runtime.h"
#include <iostream>
#include "ToyLua/Workspace.h"

int main()
{
    namespace ws = toylua::workspace;
    namespace fs = std::filesystem;
    if (ws::valid("../test.lua", ".lua") || ws::valid("/test.lua", ".lua")) return 5;
    // Use a mock source tree in the test build directory.
    if (fs::exists("CMakeCache.txt"))
    {
        fs::create_directories("ToyLuaTestRoot/Studio/ToyLua");
        fs::current_path("ToyLuaTestRoot");
        std::ofstream("CMakeLists.txt");
        std::ofstream("Studio/ToyLua/Playground.cpp");
        std::string text;
        if (!ws::save("花.lua", "a") || ws::save("花.lua", "b", true) ||
            !ws::load("花.lua", text) || text != "a" || ws::files().empty()) return 6;
    }
    toylua::Runtime r;
    auto run = [&](const std::string& code) {
        r.start(code);
        for (int i = 0; r.vm && i < 10000; ++i) r.step();
        if (r.vm || r.bytes != 0) return false;
        if (r.failed) std::cerr << r.output << '\n';
        return !r.failed;
    };
    if (!run(R"(
        assert(not os and not io and not loadfile and not require)
        cls(9)
        box(20, 20, 10, 10, 3)
        paint(15, 15, 4)
        assert(point(15,15)==4 and point(10,10)==3 and point(9,9)==9)
        circle(320,240,100,14)
        paint(320,240,12)
        assert(point(320,140)==14 and point(320,240)==12 and point(320,139)==9)
        boxfill(-10,-10,5,5,1)
        assert(point(0,0)==1 and point(-1,0)==nil)
        line(639,479,630,470,7)
        assert(point(635,475)==7 and point(639,479)==7)
        color(12,34,56)
        pset(1,1)
        local r,g,b = point(1,1)
        assert(r==12 and g==34 and b==56)
        preset(1,1)
        assert(point(1,1)==0)
        for i=1,1000 do pset(i,400,i%16) end
        print("sum", 10+20)
    )") || r.output != "sum\t30\n") return 1;
    r.start(R"(assert(key("left") and inkey()=="a" and inkey()=="")
        assert(mouseX()==10 and mouseY()==20 and mouseButton())
        wait()
        assert(time()>=0)
        flip()
        sleep(10000)
        print("awake"))");
    r.keys.insert("left");
    r.pressed.emplace_back("a");
    r.mouseX = 10;
    r.mouseY = 20;
    r.buttons[0] = true;
    for (int i = 0; i < 3; ++i)
    {
        r.frame();
        if (!r.vm || !r.paused) return 7;
    }
    r.frame();
    if (!r.output.empty() || r.wake <= r.started) return 8;
    r.wake = r.started;
    r.frame();
    if (r.output != "awake\n" || r.vm) return 9;
    r.start("while true do end");
    for (int i = 0; i < 10 && r.vm; ++i) r.step();
    if (!r.vm) return 2;
    r.stop();
    if (r.bytes || run("local =") || run("pset(1,1,16)") || run("string.rep('x', 40000000)")) return 3;
    return run("assert(point(0,0)==0)") ? 0 : 4;
}
