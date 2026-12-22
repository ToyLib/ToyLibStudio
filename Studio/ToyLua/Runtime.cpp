#include "Runtime.h"
#include "Workspace.h"
#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <numbers>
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
    return static_cast<uint32_t>(n);
}

void put(Runtime& r, int x, int y, uint32_t c)
{
    if (r.inside(x, y))
    {
        r.pixels[y * r.width + x] = c;
        r.dirty = true;
    }
}

void rasterLine(Runtime&, int, int, int, int, uint32_t);

int line(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2), ex = coord(L, 3), ey = coord(L, 4);
    rasterLine(r, x, y, ex, ey, color(L, 5, r.ink));
    return 0;
}

void rasterLine(Runtime& r, int x, int y, int ex, int ey, uint32_t c)
{
    int dx = abs(ex - x), dy = -abs(ey - y), err = dx + dy;
    for (;;)
    {
        put(r, x, y, c);
        if (x == ex && y == ey) break;
        int twice = 2 * err;
        if (twice >= dy) { err += dy; x += x < ex ? 1 : -1; }
        if (twice <= dx) { err += dx; y += y < ey ? 1 : -1; }
    }
}

template<bool fill>
int box(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2), a = coord(L, 3), b = coord(L, 4);
    auto c = color(L, 5, r.ink);
    if (a < x) std::swap(a, x);
    if (b < y) std::swap(b, y);
    for (int j = std::max(0, y); j <= std::min(r.height - 1, b); ++j)
    {
        if (fill || j == y || j == b)
            for (int i = std::max(0, x); i <= std::min(r.width - 1, a); ++i) put(r, i, j, c);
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
    auto c = color(L, 3, r.ink);
    if (!r.inside(x, y)) return 0;
    auto old = r.pixels[y * r.width + x];
    if (c == old) return 0;
    std::vector<int> pending;
    auto visit = [&](int i, int j) {
        int p = j * r.width + i;
        if (r.inside(i, j) && r.pixels[p] == old)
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
        x = p % r.width;
        y = p / r.width;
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

int circleFill(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2), radius = coord(L, 3);
    luaL_argcheck(L, radius >= 0, 3, "negative radius");
    auto c = color(L, 4, r.ink);
    for (int j = std::max(0, y-radius); j <= std::min(r.height-1, y+radius); ++j)
    {
        int half = int(std::sqrt(radius*radius - (j-y)*(j-y)));
        for (int i = std::max(0, x-half); i <= std::min(r.width-1, x+half); ++i) put(r, i, j, c);
    }
    return 0;
}

template<bool arc>
int curve(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L, 1), y = coord(L, 2), rx = coord(L, 3), ry = arc ? rx : coord(L, 4);
    luaL_argcheck(L, rx >= 0 && ry >= 0, 3, "negative radius");
    double start = arc ? luaL_checknumber(L, 4) : 0;
    double end = arc ? luaL_checknumber(L, 5) : 360;
    luaL_argcheck(L, std::isfinite(start) && std::abs(end-start) <= 360, 5, "arc exceeds 360 degrees");
    auto c = color(L, arc ? 6 : 5, r.ink);
    constexpr double deg = std::numbers::pi / 180;
    int steps = std::max(1, int(std::ceil(std::abs(end-start) * deg * std::max(rx,ry))));
    int px = 0, py = 0;
    for (int i = 0; i <= steps; ++i)
    {
        double a = (start + (end-start)*i/steps) * deg;
        int nx = x + int(std::round(rx * std::cos(a)));
        int ny = y + int(std::round(ry * std::sin(a)));
        if (i) rasterLine(r, px, py, nx, ny, c);
        px = nx;
        py = ny;
    }
    return 0;
}

int polygon(lua_State* L)
{
    auto& r = runtime(L);
    luaL_checktype(L, 1, LUA_TTABLE);
    size_t n = lua_rawlen(L, 1);
    luaL_argcheck(L, n >= 6 && n <= 512 && n%2 == 0, 1, "expected 3..256 pairs of coordinates");
    auto c = color(L, 2, r.ink);
    int points[512];
    for (size_t i = 0; i < n; ++i)
    {
        lua_rawgeti(L, 1, lua_Integer(i+1));
        points[i] = coord(L, -1);
        lua_pop(L, 1);
    }
    for (size_t i = 0; i < n; i += 2)
        rasterLine(r, points[i], points[i+1], points[(i+2)%n], points[(i+3)%n], c);
    return 0;
}

// Store captured images in Lua-owned memory so they count against the VM budget.
int capture(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L,1), y = coord(L,2), a = coord(L,3), b = coord(L,4);
    luaL_argcheck(L, r.inside(x,y) && r.inside(a,b) && a>=x && b>=y, 1, "invalid image rectangle");
    int w = a-x+1, h = b-y+1;
    auto* data = static_cast<uint32_t*>(lua_newuserdatauv(L, (2+w*h)*sizeof(uint32_t), 0));
    luaL_setmetatable(L, "ToyLua.Image");
    data[0] = w;
    data[1] = h;
    for (int j = 0; j < h; ++j)
        std::copy_n(r.pixels.data()+(y+j)*r.width+x, w, data+2+j*w);
    return 1;
}

int stamp(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L,1), y = coord(L,2);
    auto* data = static_cast<uint32_t*>(luaL_checkudata(L, 3, "ToyLua.Image"));
    int w = int(data[0]), h = int(data[1]);
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) put(r, x+i, y+j, data[2+j*w+i]);
    return 0;
}

int drawText(lua_State* L)
{
    auto& r = runtime(L);
    int x = coord(L,1), y = coord(L,2);
    size_t length;
    const char* str = luaL_checklstring(L, 3, &length);
    if (!length) return 0;
    luaL_argcheck(L, length <= 1024, 3, "text too long");
    auto c = color(L, 4, r.ink);
    if (!r.font)
    {
        if (!TTF_Init()) return luaL_error(L, "cannot initialize text");
        r.font = TTF_OpenFont("ToyKit/Assets/Font/rounded-mplus-1c-bold.ttf", 16);
        if (!r.font) { TTF_Quit(); return luaL_error(L, "font unavailable"); }
    }
    SDL_Surface* glyphs = TTF_RenderText_Solid(r.font, str, length, {255,255,255,255});
    if (!glyphs) return luaL_error(L, "cannot render text");
    auto* mask = static_cast<Uint8*>(glyphs->pixels);
    for (int j = 0; j < glyphs->h; ++j)
        for (int i = 0; i < glyphs->w; ++i)
            if (mask[j*glyphs->pitch+i]) put(r, x+i, y+j, c);
    SDL_DestroySurface(glyphs);
    return 0;
}

int pauseFrame(lua_State* L)
{
    auto& r = runtime(L);
    r.paused = r.animated = true;
    return lua_yield(L, 0);
}

double spatial(lua_State* L, int i)
{
    double v = luaL_checknumber(L,i);
    luaL_argcheck(L, std::abs(v)<=8192, i, "coordinate outside -8192..8192");
    return v;
}

Vec3 position(lua_State* L, int i=1)
{
    return {spatial(L,i), spatial(L,i+1), spatial(L,i+2)};
}

Canvas3D canvas(Runtime& r)
{
    r.dirty = true;
    return {r.scene,r.pixels,r.width,r.height,r.palette};
}

int record(lua_State* L, const Primitive& object)
{
    auto& objects = runtime(L).preview->objects;
    if (objects.size() >= 2048) return luaL_error(L,"ToyLib preview: too many primitives (use cls)");
    objects.push_back(object);
    return 0;
}

template<Shape shape>
int solid(lua_State* L)
{
    auto& r = runtime(L);
    constexpr bool floor = shape==Shape::Floor;
    Vec3 center = floor ? Vec3{} : position(L);
    constexpr int index = floor ? 1 : 4;
    double size = spatial(L,index);
    luaL_argcheck(L, size>0, index, "expected positive size");
    uint32_t base = color(L,index+1,r.ink);
    if constexpr (floor)
    {
        double grid = lua_isnoneornil(L,3) ? 0 : spatial(L,3);
        luaL_argcheck(L, grid>=0, 3, "expected nonnegative grid spacing");
        if (r.preview) return record(L,{shape,center,{},size,r.scene.yaw,grid,base});
        canvas(r).floor(size/2,base,grid);
        return 0;
    }
    if (r.preview) return record(L,{shape,center,{},size,r.scene.yaw,0,base});
    auto draw = canvas(r);
    constexpr bool cube = shape==Shape::Cube;
    draw.shadow(center,cube ? size/2 : size,cube);
    // Keep fully lit faces indexed. Shaded faces use the current palette RGB.
    auto shade = [&](double light) -> uint32_t {
        if (light>=1) return base;
        uint32_t rgb = base<16 ? r.palette[base] : base;
        uint32_t result = 0xff000000;
        for (int shift : {0,8,16})
            result |= uint32_t(((rgb>>shift)&255)*light)<<shift;
        return result;
    };
    if constexpr (shape==Shape::Sphere)
    {
        constexpr double step = std::numbers::pi/12;
        auto normal = [](double a,double b) -> Vec3 {
            return {std::cos(a)*std::cos(b),std::sin(b),std::sin(a)*std::cos(b)};
        };
        const Vec3 light = Vec3{-1,2,3}.unit();
        for (int j=-6;j<6;++j)
            for (int i=0;i<24;++i)
            {
                double a=i*step, b=j*step;
                double diffuse=normal(a+step/2,b+step/2).dot(light);
                draw.face(center+normal(a,b)*size, center+normal(a+step,b)*size,
                          center+normal(a+step,b+step)*size, center+normal(a,b+step)*size,
                          shade(0.4+0.65*std::max(0.0,diffuse)));
            }
    }
    else
    {
        double h=size/2;
        Vec3 x{h,0,0}, y{0,h,0}, z{0,0,h};
        auto plane = [&](Vec3 p,Vec3 u,Vec3 v,uint32_t c) {
            draw.face(p-u-v,p+u-v,p+u+v,p-u+v,c);
        };
        for (double side : {-1.,1.})
        {
            plane(center+z*side,x,y,base);
            plane(center+x*side,y,z,shade(0.55));
            plane(center+y*side,x,z,shade(0.8));
        }
    }
    return 0;
}

const luaL_Reg api[] = {
    {"camera", [](lua_State* L) { runtime(L).scene.eye=position(L); return 0; }},
    {"lookat", [](lua_State* L) { runtime(L).scene.target=position(L); return 0; }},
    {"rotateY", [](lua_State* L) {
        double degrees=luaL_checknumber(L,1);
        luaL_argcheck(L,std::isfinite(degrees),1,"expected finite angle");
        runtime(L).scene.yaw=std::fmod(degrees,360.0)*std::numbers::pi/180;
        return 0;
    }},
    {"cube", solid<Shape::Cube>}, {"sphere", solid<Shape::Sphere>}, {"floor3d", solid<Shape::Floor>},
    {"line3d", [](lua_State* L) {
        auto& r=runtime(L);
        Vec3 a=position(L), b=position(L,4);
        auto c=color(L,7,r.ink);
        if (r.preview) return record(L,{Shape::Line,a,b,0,r.scene.yaw,0,c});
        canvas(r).line(a,b,c);
        return 0;
    }},
    {"circlefill", circleFill}, {"ellipse", curve<false>}, {"arc", curve<true>},
    {"polygon", polygon}, {"get", capture}, {"put", stamp}, {"text", drawText},
    {"triangle", [](lua_State* L) {
        auto& r = runtime(L);
        int x = coord(L,1), y = coord(L,2), a = coord(L,3), b = coord(L,4);
        int u = coord(L,5), v = coord(L,6);
        auto c = color(L,7,r.ink);
        rasterLine(r,x,y,a,b,c);
        rasterLine(r,a,b,u,v,c);
        rasterLine(r,u,v,x,y,c);
        return 0;
    }},
    {"screen", [](lua_State* L) {
        auto& r = runtime(L);
        int w = coord(L,1), h = coord(L,2);
        luaL_argcheck(L, w >= 1 && w <= 1280 && h >= 1 && h <= 960, 1, "maximum 1280 x 960");
        r.width = w;
        r.height = h;
        r.scene = {};
        if (r.preview) r.preview->clear(0);
        r.pixels.assign(w*h, r.preview ? PreviewFrame::transparent : 0);
        r.dirty = true;
        return 0;
    }},
    {"palette", [](lua_State* L) {
        auto& r = runtime(L);
        auto index = color(L,1,0);
        uint32_t rgb = 0;
        for (int i = 2; i <= 4; ++i)
        {
            auto value = luaL_checkinteger(L, i);
            luaL_argcheck(L, value >= 0 && value <= 255, i, "expected 0..255");
            rgb = rgb*256 + uint32_t(value);
        }
        r.palette[index] = rgb;
        r.dirty = true;
        return 0;
    }},
    {"scroll", [](lua_State* L) {
        auto& r = runtime(L);
        int dx = coord(L,1), dy = coord(L,2);
        auto background = color(L,3,0);
        r.scene.clearDepth();
        auto old = r.pixels;
        std::fill(r.pixels.begin(), r.pixels.end(), background);
        for (int j = 0; j < r.height; ++j)
            for (int i = 0; i < r.width; ++i) put(r,i+dx,j+dy,old[j*r.width+i]);
        r.dirty = true;
        return 0;
    }},
    {"savepng", [](lua_State* L) {
        if (runtime(L).preview) return luaL_error(L,"savepng requires F5");
        size_t length;
        auto* name = luaL_checklstring(L, 1, &length);
        if (!runtime(L).exportPNG(std::string(name, length)))
            return luaL_error(L, "PNG save failed: use a new filename ending in .png");
        return 0;
    }},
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
        auto background = color(L,1,0);
        if (r.preview) r.preview->clear(background);
        std::fill(r.pixels.begin(), r.pixels.end(), r.preview ? PreviewFrame::transparent : background);
        r.scene.clear();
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
            r.ink = rgb | 0xff000000;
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
        auto& r = runtime(L);
        if (!r.inside(x,y)) { lua_pushnil(L); return 1; }
        auto c = r.pixels[y*r.width+x];
        if (r.preview && c==PreviewFrame::transparent) c=r.preview->background;
        if (c < 16) { lua_pushinteger(L, c); return 1; }
        c &= 0xffffff;
        for (int i = 0; i < 16; ++i)
            if (r.palette[i] == c) { lua_pushinteger(L, i); return 1; }
        lua_pushinteger(L, c >> 16);
        lua_pushinteger(L, (c >> 8) & 255);
        lua_pushinteger(L, c & 255);
        return 3;
    }},
    {nullptr, nullptr}
};
}

const uint32_t* Runtime::render()
{
    display.resize(pixels.size());
    std::transform(pixels.begin(), pixels.end(), display.begin(), [&](uint32_t c) {
        return c < 16 ? palette[c] | 0xff000000 : c;
    });
    return display.data();
}

bool Runtime::exportPNG(const std::string& name)
{
    if (!workspace::valid(name, ".png") || !workspace::ready()) return false;
    auto path = workspace::pathFor(name);
    std::error_code ec;
    if (std::filesystem::is_symlink(path, ec) || std::filesystem::exists(path, ec) || ec) return false;
    render();
    auto* image = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ARGB8888, display.data(), width*4);
    if (!image) return false;
    auto bytes = path.u8string();
    bool ok = IMG_SavePNG(image, reinterpret_cast<const char*>(bytes.c_str()));
    SDL_DestroySurface(image);
    return ok;
}

void Runtime::start(const std::string& source)
{
    stop();
    started = wake = Clock::now();
    paused = animated = false;
    pressed.clear();
    failed = false;
    output.clear();
    ink = 15;
    palette = defaults;
    width = 640;
    height = 480;
    scene = {};
    if (preview) preview->clear(0);
    pixels.assign(width * height, preview ? PreviewFrame::transparent : 0);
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
    luaL_newmetatable(vm, "ToyLua.Image");
    lua_pushboolean(vm, 0);
    lua_setfield(vm, -2, "__metatable");
    lua_pop(vm, 1);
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
    if (font)
    {
        TTF_CloseFont(font);
        TTF_Quit();
        font = nullptr;
    }
    if (vm) lua_close(vm);
    vm = nullptr;
}
}
