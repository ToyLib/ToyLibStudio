#include "Graphics/Effect/VKSimulationBuffers.h"
#include "Render/VK/VKRenderer.h"
#include "Render/VK/VKUtil.h"
#include "Render/VK/Pipeline/VKComputePipeline.h"
#include <cstring>
#include <stdexcept>

namespace toy {
void VKSimulationBuffers::Release(VKRenderer& renderer, std::unique_ptr<VKComputePipeline> pipeline)
{
    renderer.ComputeQueue().Cancel(this);
    if (pipeline || mBuffers[0] || mBuffers[1])
    {
        renderer.RetireComputeResources(std::move(pipeline),
                                        {{mBuffers[0], mMemory[0]}, {mBuffers[1], mMemory[1]}});
    }
    mBuffers = {};
    mMemory = {};
    mRead = mQueued = 0;
}

static void Upload(VkDevice device, VkDeviceMemory memory, std::span<const std::byte> bytes)
{
    void* mapped{};
    if (vkMapMemory(device, memory, 0, bytes.size(), 0, &mapped) != VK_SUCCESS)
    {
        throw std::runtime_error("Cannot map simulation buffer");
    }
    std::memcpy(mapped, bytes.data(), bytes.size());
    vkUnmapMemory(device, memory);
}

void VKSimulationBuffers::Reset(VKRenderer& renderer, std::span<const std::byte> initial)
{
    Release(renderer, nullptr);
    if (initial.empty())
    {
        return;
    }
    try
    {
        for (unsigned i = 0; i < 2; ++i)
        {
            if (!vkutil::CreateBuffer_HostVisible(renderer.GetVKPhysicalDevice(), renderer.GetVKDevice(),
                                                  initial.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                                  mBuffers[i], mMemory[i]))
            {
                throw std::runtime_error("Cannot allocate simulation buffers");
            }
        }
        Upload(renderer.GetVKDevice(), Memory(), initial);
    }
    catch (...)
    {
        Release(renderer, nullptr);
        throw;
    }
}

void VKSimulationBuffers::UploadCPU(VKRenderer& renderer, std::span<const std::byte> data)
{
    // Compute 初期化失敗時だけ使用。飛行中の描画が参照している領域を上書きしない。
    renderer.WaitIdle();
    Upload(renderer.GetVKDevice(), Memory(), data);
}
} // namespace toy
