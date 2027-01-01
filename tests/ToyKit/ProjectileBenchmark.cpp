#include "KitGameplay/Projectile/ProjectileBehavior.h"
#include "KitGameplay/Projectile/ProjectileDesc.h"
#include "KitScript/LuaEngine.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
#ifdef __APPLE__
#include <malloc/malloc.h>
#endif

namespace {
using Clock = std::chrono::steady_clock;
double Milliseconds(Clock::duration time)
{
    return std::chrono::duration<double, std::milli>(time).count();
}

double HeapMiB()
{
#ifdef __APPLE__
    malloc_statistics_t stats{};
    malloc_zone_statistics(nullptr, &stats);
    return stats.size_in_use / 1048576.;
#else
    return -1;
#endif
}

double Median(std::vector<double> values)
{
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}
}

// Run from the repository root. Only measure Lua behaviors, without actors or rendering.
int main(int argc, char** argv)
{
    using namespace toy::kit;
    std::ifstream file(argc > 1 ? argv[1] : "Game/OniTaiji/KitGear/Scripts/Projectiles/VolleyHome.lua");
    if (!file) return 1;
    const std::string source{std::istreambuf_iterator<char>(file), {}};
    std::puts("shots,create_ms,first_tick_ms,heap_MiB,VMs");
    for (int count : {8, 256, 1024, MaxProjectileCount})
    {
        std::vector<double> create, tick, heap;
        int states = 0;
        for (int trial = 0; trial < 10; ++trial)
        {
            const auto initial = LuaEngine::LiveStates();
            {
                std::vector<ProjectileBehavior> shots;
                shots.reserve(count);
                const auto baseline = HeapMiB();
                const auto start = Clock::now();
                for (int i = 0; i < count; ++i)
                    shots.push_back(LuaProjectileBehavior(source));
                const auto elapsed = Clock::now() - start;
                const auto memory = HeapMiB() - baseline;
                states = LuaEngine::LiveStates() - initial;
                const auto first = Clock::now();
                for (auto& shot : shots)
                    if (shot({0, 1.f / 60, true}).empty()) return 2;
                const auto update = Clock::now() - first;
                if (trial > 0)
                {
                    create.push_back(Milliseconds(elapsed));
                    tick.push_back(Milliseconds(update));
                    heap.push_back(baseline < 0 ? -1 : memory);
                }
            }
            if (LuaEngine::LiveStates() != initial) return 3;
        }
        std::printf("%d,%.3f,%.3f,%.3f,%d\n", count, Median(create), Median(tick), Median(heap), states);
    }
}
