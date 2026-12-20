#pragma once

// Enabled only for the benchmark build. All samples belong to its simulation thread.
#ifdef TOY_CHARACTER_PROFILE
#include <chrono>
#include <cstddef>

namespace toy::kit::profile {
struct Sample
{
    struct Counter { double us = 0; int calls = 0; };
    Counter catalog, declarations, graph;
    Counter sense, decide, transition, behavior, request, actionUpdate;
};
inline thread_local Sample* active = nullptr;
struct Timer
{
    using Clock = std::chrono::steady_clock;
    Sample::Counter* counter;
    Clock::time_point begin;
    explicit Timer(Sample::Counter Sample::*field) : counter(active ? &(active->*field) : nullptr)
    {
        if (counter)
        {
            begin = Clock::now();
        }
    }
    ~Timer()
    {
        if (!counter)
        {
            return;
        }
        counter->us += std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
        ++counter->calls;
    }
};
std::size_t LuaBytes();
void CollectLua();
}
#define TOY_PROFILE_SCOPE(field) ::toy::kit::profile::Timer measure_##field(&::toy::kit::profile::Sample::field)
#else
#define TOY_PROFILE_SCOPE(field) ((void)0)
#endif
