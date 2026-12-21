#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct lua_State;

namespace toylua
{
struct Runtime
{
    static constexpr int W = 640, H = 480;
    static constexpr uint32_t palette[] = {
        0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
        0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff
    };
    std::vector<uint32_t> pixels = std::vector<uint32_t>(W * H, 0xff000000);
    uint32_t ink = palette[15];
    std::string output;
    lua_State* vm = nullptr;
    size_t bytes = 0;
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
