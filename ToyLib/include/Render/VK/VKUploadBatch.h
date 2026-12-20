#pragma once

#include <vulkan/vulkan.h>
#include <algorithm>
#include <cassert>
#include <cstring>
#include <span>
#include <vector>

namespace toy
{
// One batch describes one mapped staging page. The page owner keeps its storage
// mapped for the entire lifetime of the batch, including in-flight submissions.
class VKUploadBatch
{
public:
    enum class State { Free, Pending, Recorded, Submitted };
    struct Copy
    {
        uint64_t ticket;
        VkDeviceSize offset, size;
        VkImage image{};
        uint32_t width{}, height{};
        VkBuffer buffer{};
        VkDeviceSize destination{};
        VkPipelineStageFlags2 stages{};
        VkAccessFlags2 access{};
    };

    explicit VKUploadBatch(std::span<std::byte> mapping) : mMapping(mapping) {}

    static VkDeviceSize ImageBytes(uint32_t width, uint32_t height)
    {
        const auto pixels = VkDeviceSize(width) * height;
        return pixels > UINT64_MAX / 4 ? 0 : pixels * 4;
    }

    bool Fits(VkDeviceSize bytes) const
    {
        return (mState == State::Free || mState == State::Pending) &&
               bytes && bytes % 4 == 0 && bytes <= mMapping.size() - mUsed &&
               mCopies.size() < 4096;
    }

    bool AddImage(uint64_t ticket, const void* pixels, VkImage image, uint32_t width, uint32_t height)
    {
        return image && Add({ticket, mUsed, ImageBytes(width, height), image, width, height}, pixels);
    }

    bool AddBuffer(uint64_t ticket, std::span<const std::byte> data, VkBuffer buffer,
                   VkDeviceSize capacity, VkDeviceSize offset,
                   VkPipelineStageFlags2 stages, VkAccessFlags2 access)
    {
        if (!buffer || !stages || !access || offset % 4 || offset > capacity ||
            data.size() > capacity - offset)
        {
            return false;
        }
        Copy copy{ticket, mUsed, data.size()};
        copy.buffer = buffer;
        copy.destination = offset;
        copy.stages = stages;
        copy.access = access;
        return Add(copy, data.data());
    }

    bool Cancel(uint64_t ticket)
    {
        if (mState != State::Pending)
        {
            return false;
        }
        auto it = std::find_if(mCopies.begin(), mCopies.end(),
                               [ticket](const Copy& copy) { return copy.ticket == ticket; });
        if (it == mCopies.end())
        {
            return false;
        }
        mCopies.erase(it);
        if (mCopies.empty())
        {
            Reset();
        }
        else
        {
            mUsed = mCopies.back().offset + mCopies.back().size;
        }
        return true;
    }

    State Status() const { return mState; }
    auto Copies() const { return std::span<const Copy>(mCopies); }
    void Recorded()
    {
        assert(mState == State::Pending);
        mState = State::Recorded;
    }
    void Submitted(uint64_t serial)
    {
        assert(mState == State::Recorded && serial);
        mSerial = serial;
        mState = State::Submitted;
    }
    void Completed(uint64_t serial)
    {
        if (mState == State::Submitted && mSerial <= serial)
        {
            Reset();
        }
    }
    void FinishedImmediate()
    {
        if (mState == State::Recorded)
        {
            Reset();
        }
    }
    void DiscardRecording()
    {
        if (mState == State::Recorded)
        {
            Reset();
        }
    }

private:
    bool Add(Copy copy, const void* source)
    {
        if (!source || !copy.ticket || !Fits(copy.size))
        {
            return false;
        }
        mCopies.push_back(copy);
        std::memcpy(mMapping.data() + mUsed, source, copy.size);
        mUsed += copy.size;
        mState = State::Pending;
        return true;
    }
    void Reset()
    {
        mCopies.clear();
        mUsed = mSerial = 0;
        mState = State::Free;
    }

    State mState{State::Free};
    std::span<std::byte> mMapping;
    std::vector<Copy> mCopies;
    VkDeviceSize mUsed{};
    uint64_t mSerial{};
};
}
