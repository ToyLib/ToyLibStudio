#pragma once

#include "Render/VK/VKUploadBatch.h"
#include "Render/VK/VKUtil.h"

namespace toy
{
// Render-thread only. Pages follow the same submission serials as device retirement.
// Pending pages survive skipped frames. Only coherent mappings are admitted.
class VKUploadQueue
{
public:
    static constexpr size_t PageBytes = 2u << 20;
    static constexpr size_t Budget = 32u << 20;
    struct Counters
    {
        uint64_t allocations{}, recorded{}, bytes{}, cancelled{}, batches{};
        uint64_t outsideUpdate{}, exhausted{}, immediate{};
        size_t reserved{}, peak{};
    };

    VKUploadQueue(VkPhysicalDevice physical, VkDevice device) : mPhysical(physical), mDevice(device) {}
    VKUploadQueue(const VKUploadQueue&) = delete;
    VKUploadQueue& operator=(const VKUploadQueue&) = delete;

    const Counters& Stats() const { return mStats; }
    void SetAccepting(bool accepting) { mAccepting = accepting && mDevice; }
    bool Pending() const
    {
        for (const auto& page : mPages)
        {
            if (page.batch.Status() == State::Pending)
            {
                return true;
            }
        }
        return false;
    }

    // Destinations must be fresh, with distinct non-overlapping ranges. Owners
    // cancel before release and use device retirement after recording.
    uint64_t Image(const void* pixels, VkImage image, uint32_t width, uint32_t height)
    {
        auto* batch = Reserve(VKUploadBatch::ImageBytes(width, height));
        if (!batch || !batch->AddImage(++mNext, pixels, image, width, height))
        {
            return 0;
        }
        return mNext;
    }

    uint64_t Buffer(std::span<const std::byte> data, VkBuffer buffer, VkDeviceSize capacity,
                    VkDeviceSize offset, VkPipelineStageFlags2 stages, VkAccessFlags2 access)
    {
        auto* batch = Reserve(data.size());
        if (!batch || !batch->AddBuffer(++mNext, data, buffer, capacity, offset, stages, access))
        {
            return 0;
        }
        return mNext;
    }

    void Cancel(uint64_t ticket)
    {
        if (!ticket || ticket <= mLastRecorded)
        {
            return;
        }
        for (auto& page : mPages)
        {
            if (page.batch.Cancel(ticket))
            {
                ++mStats.cancelled;
                return;
            }
        }
    }

    static void CopyImage(VkCommandBuffer cmd, VkBuffer src, VkDeviceSize offset,
                          VkImage dst, uint32_t width, uint32_t height)
    {
        vkutil::CmdTransitionImageLayout(cmd, dst, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_2_NONE, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            VK_ACCESS_2_NONE, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        VkBufferImageCopy region{};
        region.bufferOffset = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {width, height, 1};
        vkCmdCopyBufferToImage(cmd, src, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        vkutil::CmdTransitionImageLayout(cmd, dst, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_2_TRANSFER_BIT,
            VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
            VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }

    void Record(VkCommandBuffer cmd)
    {
        if (!Pending())
        {
            return;
        }
        ++mStats.batches;
        mLastRecorded = mNext;
        VkPipelineStageFlags2 stages{};
        VkAccessFlags2 access{};
        for (auto& page : mPages)
        {
            if (page.batch.Status() != State::Pending)
            {
                continue;
            }
            for (const auto& copy : page.batch.Copies())
            {
                if (copy.image)
                {
                    CopyImage(cmd, page.buffer, copy.offset, copy.image, copy.width, copy.height);
                }
                else
                {
                    VkBufferCopy region{copy.offset, copy.destination, copy.size};
                    vkCmdCopyBuffer(cmd, page.buffer, copy.buffer, 1, &region);
                    stages |= copy.stages;
                    access |= copy.access;
                }
                ++mStats.recorded;
                mStats.bytes += copy.size;
            }
            page.batch.Recorded();
        }
        if (stages)
        {
            vkutil::CmdMemoryBarrier(cmd, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                                     VK_ACCESS_2_TRANSFER_WRITE_BIT, stages, access);
        }
    }

    void Submitted(uint64_t serial)
    {
        for (auto& page : mPages)
        {
            if (page.batch.Status() == State::Recorded)
            {
                page.batch.Submitted(serial);
            }
        }
    }
    void Completed(uint64_t serial)
    {
        for (auto& page : mPages)
        {
            page.batch.Completed(serial);
        }
        ReleaseOversized();
    }
    // Synchronous readback used a separate command buffer, not a frame serial.
    void FinishedImmediate()
    {
        ++mStats.immediate;
        for (auto& page : mPages)
        {
            page.batch.FinishedImmediate();
        }
        ReleaseOversized();
    }

    void DiscardRecording()
    {
        for (auto& page : mPages)
        {
            page.batch.DiscardRecording();
        }
    }

    void Shutdown()
    {
        mAccepting = false;
        for (auto& page : mPages)
        {
            Destroy(page);
        }
        mPages.clear();
        mDevice = VK_NULL_HANDLE;
    }

private:
    using State = VKUploadBatch::State;
    struct Page
    {
        VkBuffer buffer;
        VkDeviceMemory memory;
        size_t capacity;
        VKUploadBatch batch;
    };

    void Destroy(Page& page)
    {
        vkUnmapMemory(mDevice, page.memory);
        vkDestroyBuffer(mDevice, page.buffer, nullptr);
        vkFreeMemory(mDevice, page.memory, nullptr);
        mStats.reserved -= page.capacity;
    }
    void ReleaseOversized()
    {
        std::erase_if(mPages, [&](Page& page) {
            if (page.capacity <= PageBytes || page.batch.Status() != State::Free)
            {
                return false;
            }
            Destroy(page);
            return true;
        });
    }

    VKUploadBatch* Reserve(VkDeviceSize bytes)
    {
        if (!mAccepting)
        {
            ++mStats.outsideUpdate;
            return nullptr;
        }
        if (!bytes || bytes % 4)
        {
            return nullptr;
        }
        for (auto& page : mPages)
        {
            if (page.batch.Fits(bytes))
            {
                return &page.batch;
            }
        }

        const auto size = std::max<VkDeviceSize>(PageBytes, bytes);
        VkBuffer buffer{};
        VkDeviceMemory memory{};
        if (size > Budget - mStats.reserved ||
            !vkutil::CreateBuffer_HostVisible(mPhysical, mDevice, size,
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, buffer, memory))
        {
            ++mStats.exhausted;
            return nullptr;
        }
        void* mapping{};
        if (vkMapMemory(mDevice, memory, 0, size, 0, &mapping) != VK_SUCCESS)
        {
            vkDestroyBuffer(mDevice, buffer, nullptr);
            vkFreeMemory(mDevice, memory, nullptr);
            ++mStats.exhausted;
            return nullptr;
        }
        mPages.push_back({buffer, memory, size, VKUploadBatch({static_cast<std::byte*>(mapping), size})});
        ++mStats.allocations;
        mStats.reserved += size;
        mStats.peak = std::max(mStats.peak, mStats.reserved);
        return &mPages.back().batch;
    }

    VkPhysicalDevice mPhysical;
    VkDevice mDevice;
    std::vector<Page> mPages;
    Counters mStats;
    uint64_t mNext{}, mLastRecorded{};
    bool mAccepting{};
};
}
