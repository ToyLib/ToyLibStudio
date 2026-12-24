#pragma once

#include <array>
#include <cstdint>
#include <cstddef>

namespace toy
{
enum class GpuProfileMode { Off, Frame, Passes };

struct GpuTiming
{
    const char* name{}; // Static label, independent of the current graph.
    int index{-1};
    double ms{};
};

struct GpuSample
{
    static constexpr unsigned MaxPasses = 32;
    static constexpr unsigned MaxQueries = 2 + MaxPasses * 2;
    uint64_t frame{}, session{};
    unsigned count{}, omitted{};
    double ms{};
    std::array<GpuTiming, MaxPasses> passes{};
    unsigned QueryCount() const { return 2 + count * 2; }
};

struct GpuProfile
{
    GpuProfileMode capability{}, mode{};
    uint64_t frame{}, session{}, missed{};
    bool groupColorScopes{};
    bool graphicsPassesOnly{};
    GpuSample latest{};
};

// The backend owns each sample until its queries are safe to reuse.
class GpuProfiler
{
public:
    virtual ~GpuProfiler() = default;
    const GpuProfile& Profile() const { return mProfile; }

    void Configure(GpuProfileMode capability, bool groupColorScopes = false, bool graphicsPassesOnly = false)
    {
        mActive = nullptr;
        mProfile = {};
        mProfile.capability = capability;
        mProfile.groupColorScopes = groupColorScopes;
        mProfile.graphicsPassesOnly = graphicsPassesOnly;
    }

    void SetMode(GpuProfileMode requested)
    {
        const auto mode = requested > mProfile.capability ? mProfile.capability : requested;
        if (mode == mProfile.mode)
        {
            return;
        }
        mProfile.mode = mode;
        ++mProfile.session;
        mProfile.latest = {};
        mProfile.missed = 0;
    }

    void Advance() { ++mProfile.frame; }
    void Miss() { ++mProfile.missed; }

    void Start(GpuSample& sample)
    {
        if (mProfile.mode == GpuProfileMode::Off)
        {
            return;
        }
        sample = {};
        sample.frame = mProfile.frame;
        sample.session = mProfile.session;
        mActive = &sample;
        mDetailed = mProfile.mode == GpuProfileMode::Passes;
        Stamp(0);
    }

    bool BeginPass(const char* name, int index = -1)
    {
        if (!mActive || !mDetailed)
        {
            return false;
        }
        if (mActive->count == GpuSample::MaxPasses)
        {
            ++mActive->omitted;
            return false;
        }
        Stamp(1 + 2 * mActive->count);
        mActive->passes[mActive->count++] = {name, index};
        return true;
    }

    void EndPass() { Stamp(2 * mActive->count); }
    void Finish()
    {
        if (mActive)
        {
            Stamp(mActive->QueryCount() - 1);
        }
        mActive = nullptr;
    }

    using Ticks = std::array<uint64_t, GpuSample::MaxQueries>;
    void Publish(GpuSample& sample, const Ticks& ticks, unsigned bits, double period)
    {
        if (!bits || bits > 64 || sample.session != mProfile.session ||
            sample.frame <= mProfile.latest.frame || mProfile.mode == GpuProfileMode::Off)
        {
            return;
        }
        const uint64_t mask = UINT64_MAX >> (64 - bits);
        // Ordered timestamps may wrap once. A backwards step otherwise looks like
        // an enormous unsigned duration. Preserve the last good sample on failure.
        uint64_t previous = 0;
        for (unsigned i = 1; i < sample.QueryCount(); ++i)
        {
            const uint64_t elapsed = (ticks[i] - ticks[0]) & mask;
            if (elapsed < previous || (bits == 64 && elapsed > INT64_MAX))
            {
                Miss();
                return;
            }
            previous = elapsed;
        }
        auto duration = [&](unsigned a, unsigned b) {
            return ((ticks[b] - ticks[a]) & mask) * period / 1e6;
        };
        sample.ms = duration(0, sample.QueryCount() - 1);
        for (unsigned i = 0; i < sample.count; ++i)
        {
            sample.passes[i].ms = duration(i * 2 + 1, i * 2 + 2);
        }
        mProfile.latest = sample;
    }

protected:
    virtual void Stamp(unsigned query) = 0;

private:
    GpuProfile mProfile{};
    GpuSample* mActive{};
    bool mDetailed{};
};
}
