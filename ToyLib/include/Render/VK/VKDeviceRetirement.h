#pragma once

#include "Render/VK/VKRetirementQueue.h"
#include "Render/VK/Pipeline/VKComputePipeline.h"
#include <memory>
#include <variant>
#include <vector>

namespace toy
{
struct VKRetiredImage
{
    VkSampler sampler{};
    VkImageView view{};
    VkImage image{};
    VkDeviceMemory memory{};

    void Destroy(VkDevice device) const
    {
        if (sampler)
        {
            vkDestroySampler(device, sampler, nullptr);
        }
        if (view)
        {
            vkDestroyImageView(device, view, nullptr);
        }
        if (image)
        {
            vkDestroyImage(device, image, nullptr);
        }
        if (memory)
        {
            vkFreeMemory(device, memory, nullptr);
        }
    }
};

struct VKRetiredBuffer
{
    VkBuffer buffer{};
    VkDeviceMemory memory{};

    void Destroy(VkDevice device) const
    {
        if (buffer)
        {
            vkDestroyBuffer(device, buffer, nullptr);
        }
        if (memory)
        {
            vkFreeMemory(device, memory, nullptr);
        }
    }
};

struct VKRetiredCompute
{
    std::unique_ptr<VKComputePipeline> pipeline;
    std::vector<VKRetiredBuffer> buffers;

    void Destroy(VkDevice device) const
    {
        for (const auto& buffer : buffers)
        {
            buffer.Destroy(device);
        }
        // The unique_ptr releases the pipeline when this detached item leaves scope.
    }
};

// VKRenderer owns this object. Resource wrappers hold a weak reference, never a renderer pointer.
class VKDeviceRetirement
{
public:
    explicit VKDeviceRetirement(VkDevice device) : mDevice(device) {}

    void RetireImage(VkSampler sampler, VkImageView view, VkImage image, VkDeviceMemory memory)
    {
        if (sampler || view || image || memory)
        {
            mQueue.Retire(VKRetiredImage{sampler, view, image, memory});
        }
    }

    void RetireBuffer(VkBuffer buffer, VkDeviceMemory memory)
    {
        if (buffer || memory)
        {
            mQueue.Retire(VKRetiredBuffer{buffer, memory});
        }
    }

    void RetireCompute(std::unique_ptr<VKComputePipeline> pipeline, std::vector<VKRetiredBuffer> buffers)
    {
        if (pipeline || !buffers.empty())
        {
            mQueue.Retire(VKRetiredCompute{std::move(pipeline), std::move(buffers)});
        }
    }

    void BeginRecording() { mQueue.BeginRecording(); }
    void DiscardRecording() { mQueue.DiscardRecording(); }
    uint64_t Submitted() { return mQueue.Submitted(); }
    void Completed(uint64_t serial)
    {
        mQueue.Completed(serial);
        Collect();
    }
    void DeviceIdle()
    {
        mQueue.DeviceIdle();
        Collect();
    }
    void Shutdown()
    {
        mQueue.DrainForShutdown([this](Resource resource) { Destroy(resource); });
        assert(mQueue.Pending() == 0 && mQueue.Registered() == mQueue.Released());
    }
    const auto& Stats() const { return mQueue; }

private:
    using Resource = std::variant<VKRetiredImage, VKRetiredBuffer, VKRetiredCompute>;
    void Destroy(const Resource& resource) const
    {
        std::visit([this](const auto& item) { item.Destroy(mDevice); }, resource);
    }
    void Collect()
    {
        mQueue.Collect([this](Resource resource) { Destroy(resource); });
    }
    VkDevice mDevice;
    VKRetirementQueue<Resource> mQueue;
};
} // namespace toy
