#pragma once
#include "Canvas3D.h"
#include <array>
#include <chrono>
#include <deque>
#include <set>
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;
struct TTF_Font;

namespace toylua
{
enum class Shape { Cube, Floor, Sphere, Line };
struct Primitive
{
    Shape shape;
    Vec3 center, end;
    double size, yaw, grid;
    uint32_t color;
};
struct PreviewFrame
{
    static constexpr uint32_t transparent = 0x100;
    std::vector<Primitive> objects;
    uint32_t background = 0;
    void clear(uint32_t c) { objects.clear(); background = c; }
};

struct Runtime
{
    Scene3D scene;
    PreviewFrame* preview = nullptr; // Non-owning, only set by the ToyLib player.
    int width = 640, height = 480;
    static constexpr std::array<uint32_t,16> defaults = {
        0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
        0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff
    };
    // Values 0..15 are palette indices. Explicit RGB uses opaque ARGB.
    std::array<uint32_t,16> palette = defaults;
    std::vector<uint32_t> pixels = std::vector<uint32_t>(width * height);
    std::vector<uint32_t> display;
    const uint32_t* render();
    bool exportPNG(const std::string& name);
    bool inside(int x, int y) const { return x >= 0 && x < width && y >= 0 && y < height; }
    TTF_Font* font = nullptr;
    uint32_t ink = 15;
    std::string output;
    lua_State* vm = nullptr;
    size_t bytes = 0;
    using Clock = std::chrono::steady_clock;
    Clock::time_point started, wake;
    std::set<std::string, std::less<>> keys;
    std::deque<std::string> pressed;
    int mouseX = -1, mouseY = -1;
    bool buttons[3]{};
    bool paused = false;
    bool animated = false;
    void frame();
    bool dirty = true;
    bool failed = false;

    Runtime() = default;
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    ~Runtime() { stop(); }
    void start(const std::string& source);
    void step();
    void stop();
    void finish(int status);
};
}
