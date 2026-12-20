#pragma once

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>

namespace toy
{
// Render thread, one ordered graphics queue. A fence is reusable, its submission number is not.
template<class Resource>
class VKRetirementQueue
{
public:
    void BeginRecording()
    {
        assert(!mRecording);
        mRecording = true;
    }

    uint64_t Submitted()
    {
        assert(mRecording);
        mRecording = false;
        return ++mSubmitted;
    }

    // Only after abandoning the recording. Older submissions may still reference these objects.
    void DiscardRecording()
    {
        if (!mRecording)
        {
            return;
        }
        mRecording = false;
        for (auto it = mPending.rbegin(); it != mPending.rend() && it->after > mSubmitted; ++it)
        {
            it->after = mSubmitted;
        }
    }

    void Retire(Resource resource)
    {
        mPending.push_back({mSubmitted + (mRecording ? 1u : 0u), std::move(resource)});
        ++mRegistered;
        mPeak = std::max(mPeak, mPending.size());
    }

    void Completed(uint64_t serial)
    {
        assert(serial <= mSubmitted);
        mCompleted = std::max(mCompleted, serial);
    }

    void DeviceIdle() { Completed(mSubmitted); }

    template<class Release>
    void Collect(Release release) { Drain(release, false); }

    // Device teardown only. A lost device is not a successful fence completion.
    template<class Release>
    void DrainForShutdown(Release release) { Drain(release, true); }

private:
    template<class Release>
    void Drain(Release release, bool teardown)
    {
        while (!mPending.empty() && (teardown || mPending.front().after <= mCompleted))
        {
            // Detach first. Destruction may enqueue another resource.
            auto resource = std::move(mPending.front().resource);
            mPending.pop_front();
            release(std::move(resource));
            ++mReleased;
        }
    }

public:
    std::size_t Pending() const { return mPending.size(); }
    std::size_t Peak() const { return mPeak; }
    uint64_t Registered() const { return mRegistered; }
    uint64_t Released() const { return mReleased; }

private:
    struct Entry
    {
        uint64_t after;
        Resource resource;
    };
    std::deque<Entry> mPending;
    uint64_t mSubmitted{};
    uint64_t mCompleted{};
    uint64_t mRegistered{};
    uint64_t mReleased{};
    std::size_t mPeak{};
    bool mRecording{};
};
} // namespace toy
