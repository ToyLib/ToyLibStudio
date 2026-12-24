#pragma once

#include "Render/GpuProfile.h"
#include <string_view>
#include "Render/VK/VKFrameContext.h"

namespace toy
{
// Query pools follow command-buffer slots, never swapchain images.
class VKGpuProfiler final : public GpuProfiler
{
public:
    VKGpuProfiler(const VKDeviceContext& context, const VKFrameContext& frame)
        : mDevice(context.Device()), mSlots(frame.Count())
    {
        auto physical = context.PhysicalDevice();
        VkPhysicalDeviceDriverProperties driver{};
        driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        VkPhysicalDeviceProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
        properties.pNext = &driver;
        vkGetPhysicalDeviceProperties2(physical, &properties);
        mPeriod = properties.properties.limits.timestampPeriod;
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families.data());
        mBits = families.at(context.GraphicsFamily()).timestampValidBits;
        // KosmicKrisp coalesces timestamps within a dynamic rendering scope.
        if (mBits && mPeriod > 0)
        {
            // Extra stamps around transfer/compute can also corrupt subsequent pass times.
            const bool kosmic = std::string_view(driver.driverName) == "KosmicKrisp";
            Configure(GpuProfileMode::Passes, kosmic, kosmic);
        }
    }

    ~VKGpuProfiler() override
    {
        for (auto& slot : mSlots)
        {
            if (slot.pool)
            {
                vkDestroyQueryPool(mDevice, slot.pool, nullptr);
            }
        }
    }

    // Begin succeeded: the previous submission on this slot has completed.
    void Begin(const VKFrameContext& frame)
    {
        Advance();
        mCurrent = nullptr;
        auto& slot = mSlots[frame.Index()];
        if (slot.pending)
        {
            slot.pending = false;
            if (slot.sample.session == Profile().session)
            {
                Ticks ticks{};
                auto result = vkGetQueryPoolResults(mDevice, slot.pool, 0, slot.sample.QueryCount(),
                    sizeof(ticks), ticks.data(), sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
                if (result == VK_SUCCESS)
                {
                    Publish(slot.sample, ticks, mBits, mPeriod);
                }
                else
                {
                    Miss();
                }
            }
        }
        if (Profile().mode == GpuProfileMode::Off)
        {
            return;
        }
        if (!slot.pool)
        {
            VkQueryPoolCreateInfo info{};
            info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            info.queryType = VK_QUERY_TYPE_TIMESTAMP;
            info.queryCount = GpuSample::MaxQueries;
            VkQueryPool pool{};
            if (vkCreateQueryPool(mDevice, &info, nullptr, &pool) != VK_SUCCESS)
            {
                Miss();
                return;
            }
            slot.pool = pool;
        }
        mCurrent = &slot;
        mCmd = frame.Commands();
        vkCmdResetQueryPool(mCmd, slot.pool, 0, GpuSample::MaxQueries);
        Start(slot.sample);
    }

    void Submitted()
    {
        if (mCurrent)
        {
            mCurrent->pending = true;
        }
    }

private:
    void Stamp(unsigned query) override
    {
        vkCmdWriteTimestamp2(mCmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, mCurrent->pool, query);
    }

    struct Slot
    {
        VkQueryPool pool{};
        GpuSample sample{};
        bool pending{};
    };
    VkDevice mDevice;
    std::vector<Slot> mSlots;
    Slot* mCurrent{};
    VkCommandBuffer mCmd{};
    uint32_t mBits{};
    double mPeriod{};
};
}
