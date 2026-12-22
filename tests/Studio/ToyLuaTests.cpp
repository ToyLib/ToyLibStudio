#include "ToyLua/Runtime.h"
#include <iostream>
#include <SDL3_image/SDL_image.h>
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
    if (!run(R"(
        screen(256,192)
        circlefill(10,10,5,4)
        assert(point(15,10)==4 and point(16,10)==0)
        ellipse(80,80,20,10,2)
        arc(40,40,10,0,90,9)
        assert(point(100,80)==2 and point(50,40)==9 and point(40,50)==9)
        triangle(0,0,5,0,0,5,3)
        polygon({20,20,30,20,30,30,20,30},6)
        assert(point(0,1)==3 and point(25,30)==6)
        local img = get(5,5,15,15)
        put(120,130,img)
        scroll(-1,1,8)
        assert(point(124,136)==4 and point(0,0)==8)
        palette(4,1,2,3)
        assert(point(124,136)==4 and point(256,0)==nil)
    )") || r.render()[136*256+124] != 0xff010203) return 10;
    if (fs::exists("Studio/ToyLua/Playground.cpp") && fs::current_path().filename()=="ToyLuaTestRoot")
    {
        fs::remove(ws::pathFor("test.png"));
        if (!r.exportPNG("test.png") || r.exportPNG("test.png") || r.exportPNG("../test.png")) return 11;
        auto* image = IMG_Load("Studio/ToyLua/Workspace/test.png");
        Uint8 red, green, blue, alpha;
        if (!image || image->w != 256 || image->h != 192 ||
            !SDL_ReadSurfacePixel(image,124,136,&red,&green,&blue,&alpha) ||
            red!=1 || green!=2 || blue!=3 || alpha!=255) return 12;
        SDL_DestroySurface(image);
    }
    if (run("screen(0,1)") || run("put(1,2,42)") || run("polygon({})")) return 13;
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
    if (!run(R"(
        screen(100,100)
        camera(0,0,5)
        lookat(0,0,0)
        cube(0,0,0,2,12)
        sphere(0,0,-3,1,10)
        assert(point(50,50)==12)
        pset(50,50,14)
        assert(point(50,50)==14)
        cls()
        sphere(0,0,0,1,11)
        assert(point(50,50)~=0 and point(5,5)==0)
        cls()
        cube(0,0,7,1,10)
        assert(point(50,50)==0)
        line3d(-8192,0,0,8192,0,0,9)
        assert(point(0,50)==9 and point(99,50)==9)
        cls()
        rotateY(90)
        cube(2,0,0,1,10)
        assert(point(50,50)~=0)
        cls()
        cube(2,0,0,1,10)
        assert(point(50,50)==0)
        camera(0,5,0)
        floor3d(4,7)
        assert(point(50,50)==7)
        cls()
        floor3d(4,7,1)
        local grid = point(50,58)
        assert(grid<192 and point(58,58)==7)
        cls()
        camera(0,3,4)
        floor3d(4,7,0)
        sphere(0,1,0,1,11)
        local shadow = point(50,60)
        assert(shadow>15 and shadow<170 and point(50,74)==7)
        cls()
        sphere(0,1,0,1,11)
        assert(point(50,60)==0)
        screen(64,64)
        line3d(0,3,8,0,0,0,6)
        assert(point(32,32)==6)
    )")) return 14;
    if (run("floor3d(4,7,-1)") || run("cube(0,0,0,-1)") || run("camera(0/0,1,2)") || run("rotateY(math.huge)")) return 15;
    toylua::PreviewFrame frame;
    r.preview = &frame;
    if (!run(R"(
        sphere(0,1,0,1)
        screen(80,60)
        cube(1,2,3,1)
        cls(9)
        floor3d(8,8,1)
        rotateY(90)
        cube(-1,1,0,2,12)
        sphere(1,1,0,1,11)
        line3d(0,0,0,0,3,0,14)
        assert(point(40,30)==9)
        pset(0,0,15)
    )") || frame.objects.size()!=4 || frame.background!=9 ||
        frame.objects[0].grid!=1 || frame.objects[1].shape!=toylua::Shape::Cube ||
        frame.objects[1].color!=12 || frame.objects[1].yaw<1.57 || frame.objects[1].yaw>1.58 ||
        frame.objects[2].shape!=toylua::Shape::Sphere || frame.objects[3].end.y!=3 ||
        !r.scene.depth.empty() || r.pixels[0]!=15 || r.pixels[1]!=toylua::PreviewFrame::transparent)
        return 16;
    if (!run("assert(point(0,0)==0)") || !frame.objects.empty()) return 17;
    r.preview = nullptr;
    r.start("while true do end");
    for (int i = 0; i < 10 && r.vm; ++i) r.step();
    if (!r.vm) return 2;
    r.stop();
    if (r.bytes || run("local =") || run("pset(1,1,16)") || run("string.rep('x', 40000000)")) return 3;
    return run("assert(point(0,0)==0)") ? 0 : 4;
}
