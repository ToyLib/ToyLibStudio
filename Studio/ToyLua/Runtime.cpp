#include "Runtime.h"
#include "lua.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace toylua
{
namespace
{
Runtime& runtime(lua_State* L)
{
    void* data;
    lua_getallocf(L, &data);
    return *static_cast<Runtime*>(data);
}

void* allocate(void* data, void* ptr, size_t oldSize, size_t size)
{
    auto& used = static_cast<Runtime*>(data)->bytes;
    if (!ptr) oldSize = 0;
    if (!size)
    {
        free(ptr);
        used -= oldSize;
        return nullptr;
    }
    if (size > 32 * 1024 * 1024 - (used - oldSize)) return nullptr;
    void* result = realloc(ptr, size);
    if (result) used = used - oldSize + size;
    return result;
}

int coord(lua_State* L, int index)
{
    double n = luaL_checknumber(L, index);
    luaL_argcheck(L, n >= -8192 && n <= 8192, index, "coordinate outside -8192..8192");
    return int(std::round(n));
}

uint32_t color(lua_State* L, int index, uint32_t fallback)
{
    if (lua_isnoneornil(L, index)) return fallback;
    auto n = luaL_checkinteger(L, index);
    luaL_argcheck(L, n >= 0 && n < 16, index, "palette index must be 0..15");
    return Runtime::palette[n];
}

constexpr int W = Runtime::W, H = Runtime::H;
bool inside(int x, int y) { return x >= 0 && x < W && y >= 0 && y < H; }

void put(Runtime& r, int x, int y, uint32_t c)
{
    if (inside(x, y))
    {
        r.pixels[y * W + x] = 0xff000000 | c;
        r.dirty = true;
    }
}

int line(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2), ex = coord(L, 3), ey = coord(L, 4);
    auto c = color(L, 5, r.ink);
    int dx = abs(ex - x), dy = -abs(ey - y), err = dx + dy;
    for (;;)
    {
        put(r, x, y, c);
        if (x == ex && y == ey) break;
        int twice = 2 * err;
        if (twice >= dy) { err += dy; x += x < ex ? 1 : -1; }
        if (twice <= dx) { err += dx; y += y < ey ? 1 : -1; }
    }
    return 0;
}

template<bool fill>
int box(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2), a = coord(L, 3), b = coord(L, 4);
    auto c = color(L, 5, r.ink);
    if (a < x) std::swap(a, x);
    if (b < y) std::swap(b, y);
    for (int j = std::max(0, y); j <= std::min(H - 1, b); ++j)
    {
        if (fill || j == y || j == b)
            for (int i = std::max(0, x); i <= std::min(W - 1, a); ++i) put(r, i, j, c);
        else { put(r, x, j, c); put(r, a, j, c); }
    }
    return 0;
}

int circle(lua_State* L)
{
    auto& r = runtime(L);
    int cx = coord(L, 1), cy = coord(L, 2), x = coord(L, 3);
    luaL_argcheck(L, x >= 0, 3, "negative radius");
    auto c = color(L, 4, r.ink);
    for (int y = 0, d = 1 - x; x >= y; ++y)
    {
        for (int i : {-1, 1})
            for (int j : {-1, 1})
            {
                put(r, cx + i*x, cy + j*y, c);
                put(r, cx + i*y, cy + j*x, c);
            }
        if (d >= 0) d -= 2 * --x;
        d += 2*y + 3;
    }
    return 0;
}

int paint(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2);
    auto c = color(L, 3, r.ink) | 0xff000000;
    if (!inside(x, y)) return 0;
    auto old = r.pixels[y * W + x];
    if (c == old) return 0;
    std::vector<int> pending;
    auto visit = [&](int i, int j) {
        int p = j * W + i;
        if (inside(i, j) && r.pixels[p] == old)
        {
            r.pixels[p] = c;
            pending.push_back(p);
        }
    };
    visit(x, y);
    while (!pending.empty())
    {
        int p = pending.back();
        pending.pop_back();
        x = p % W;
        y = p / W;
        visit(x-1,y); visit(x+1,y); visit(x,y-1); visit(x,y+1);
    }
    r.dirty = true;
    return 0;
}

int print(lua_State* L)
{
    auto& out = runtime(L).output;
    const int count = lua_gettop(L);
    for (int i = 1; i <= count; ++i)
    {
        size_t len;
        const char* s = luaL_tolstring(L, i, &len);
        if (out.size() >= 65536 || len >= 65536 - out.size()) return luaL_error(L, "console full");
        out.append(s, len);
        if (i < count) out += '\t';
        lua_pop(L, 1);
    }
    if (out.size() >= 65536) return luaL_error(L, "console full");
    out += '\n';
    return 0;
}

int pauseFrame(lua_State* L)
{
    auto& r = runtime(L);
    r.paused = r.animated = true;
    return lua_yield(L, 0);
}

const luaL_Reg api[] = {
    {"wait", pauseFrame}, {"flip", pauseFrame},
    {"sleep", [](lua_State* L) {
        auto ms = luaL_checknumber(L, 1);
        luaL_argcheck(L, ms >= 0 && ms <= 86400000, 1, "expected 0..86400000 ms");
        runtime(L).wake = Runtime::Clock::now() + std::chrono::milliseconds(int(ms));
        return pauseFrame(L);
    }},
    {"time", [](lua_State* L) {
        lua_pushnumber(L, std::chrono::duration<double>(Runtime::Clock::now()-runtime(L).started).count());
        return 1;
    }},
    {"key", [](lua_State* L) {
        lua_pushboolean(L, runtime(L).keys.contains(luaL_checkstring(L, 1)));
        return 1;
    }},
    {"inkey", [](lua_State* L) {
        auto& queue = runtime(L).pressed;
        if (queue.empty()) lua_pushliteral(L, "");
        else { lua_pushstring(L, queue.front().c_str()); queue.pop_front(); }
        return 1;
    }},
    {"mouseX", [](lua_State* L) { lua_pushinteger(L, runtime(L).mouseX); return 1; }},
    {"mouseY", [](lua_State* L) { lua_pushinteger(L, runtime(L).mouseY); return 1; }},
    {"mouseButton", [](lua_State* L) {
        auto button = luaL_optinteger(L, 1, 1);
        luaL_argcheck(L, button >= 1 && button <= 3, 1, "expected 1..3");
        lua_pushboolean(L, runtime(L).buttons[button-1]);
        return 1;
    }},
    {"print", print}, {"line", line}, {"box", box<false>}, {"boxfill", box<true>},
    {"circle", circle}, {"paint", paint},
    {"cls", [](lua_State* L) {
        auto& r = runtime(L);
        std::fill(r.pixels.begin(), r.pixels.end(), color(L, 1, 0) | 0xff000000);
        r.dirty = true;
        return 0;
    }},
    {"color", [](lua_State* L) {
        auto& r = runtime(L);
        if (lua_gettop(L) == 3)
        {
            uint32_t rgb = 0;
            for (int i = 1; i <= 3; ++i)
            {
                auto v = luaL_checkinteger(L, i);
                luaL_argcheck(L, v >= 0 && v <= 255, i, "expected 0..255");
                rgb = rgb * 256 + static_cast<uint32_t>(v);
            }
            r.ink = rgb;
        }
        else r.ink = color(L, 1, r.ink);
        return 0;
    }},
    {"pset", [](lua_State* L) {
        auto& r = runtime(L);
        put(r, coord(L, 1), coord(L, 2), color(L, 3, r.ink));
        return 0;
    }},
    {"preset", [](lua_State* L) {
        put(runtime(L), coord(L, 1), coord(L, 2), 0);
        return 0;
    }},
    {"point", [](lua_State* L) {
        int x = coord(L, 1), y = coord(L, 2);
        if (!inside(x,y)) { lua_pushnil(L); return 1; }
        auto c = runtime(L).pixels[y*W+x] & 0xffffff;
        for (int i = 0; i < 16; ++i)
            if (Runtime::palette[i] == c) { lua_pushinteger(L, i); return 1; }
        lua_pushinteger(L, c >> 16);
        lua_pushinteger(L, (c >> 8) & 255);
        lua_pushinteger(L, c & 255);
        return 3;
    }},
    {nullptr, nullptr}
};
}

void Runtime::start(const std::string& source)
{
    stop();
    started = wake = Clock::now();
    paused = animated = false;
    pressed.clear();
    failed = false;
    output.clear();
    ink = palette[15];
    std::fill(pixels.begin(), pixels.end(), 0xff000000);
    dirty = true;
    vm = lua_newstate(allocate, this, luaL_makeseed(nullptr));
    if (!vm) { failed = true; output = "Lua initialization failed"; return; }
    for (luaL_Reg lib : {luaL_Reg{"_G", luaopen_base}, {"math", luaopen_math},
                         {"string", luaopen_string}, {"table", luaopen_table}, {"utf8", luaopen_utf8}})
    {
        luaL_requiref(vm, lib.name, lib.func, 1);
        lua_pop(vm, 1);
    }
    // Keep scripts yieldable and omit filesystem and dynamic loading.
    for (const char* name : {"load", "loadfile", "dofile", "collectgarbage", "setmetatable"})
    {
        lua_pushnil(vm);
        lua_setglobal(vm, name);
    }
    lua_pushglobaltable(vm);
    luaL_setfuncs(vm, api, 0);
    lua_pop(vm, 1);
    int status = luaL_loadbufferx(vm, source.data(), source.size(), "@ToyLua", "t");
    if (status != LUA_OK) { finish(status); return; }
    lua_sethook(vm, [](lua_State* L, lua_Debug*) {
        if (lua_isyieldable(L)) lua_yield(L, 0);
        else luaL_error(L, "instruction limit in callback");
    }, LUA_MASKCOUNT, 50);
}

// Instruction hooks yield within a frame. Explicit waits return control until the next frame.
void Runtime::frame()
{
    auto now = Clock::now();
    if (now < wake) return;
    paused = false;
    while (vm && !paused && Clock::now() - now < std::chrono::milliseconds(5)) step();
}

void Runtime::step()
{
    int results;
    int status = lua_resume(vm, nullptr, 0, &results);
    if (status != LUA_YIELD) finish(status);
}

void Runtime::finish(int status)
{
    if (status != LUA_OK)
    {
        failed = true;
        const char* error = lua_type(vm, -1) == LUA_TSTRING ? lua_tostring(vm, -1) : nullptr;
        if (error) output.append(error, std::min<size_t>(4096, lua_rawlen(vm, -1)));
        else output += "Lua error";
    }
    stop();
}

void Runtime::stop()
{
    if (vm) lua_close(vm);
    vm = nullptr;
}
}
