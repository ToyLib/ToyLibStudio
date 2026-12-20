#include "Render/VK/VKComputeQueue.h"
#include <stdexcept>
#include "Render/VK/Pipeline/VKComputePipeline.h"

namespace toy
{
namespace
{
void SynchronizeOutput(VkCommandBuffer cmd, const VKComputeOutput& output, bool before)
{
    // Finish earlier reads before overwriting, then publish the result to consumers.
    VkBufferMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = output.buffer;
    barrier.size = VK_WHOLE_SIZE;
    barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    barrier.dstAccessMask = before ? VK_ACCESS_2_SHADER_WRITE_BIT : output.nextAccess;
    constexpr auto compute = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    {
        VkDependencyInfo dependency{};
        dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        barrier.srcStageMask = before ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : compute;
        barrier.dstStageMask = before ? compute : output.nextStages;
        dependency.bufferMemoryBarrierCount = 1;
        dependency.pBufferMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(cmd, &dependency);
    }
}
} // namespace

void RecordComputeDispatch(VkCommandBuffer cmd, const VKComputePipeline& pipeline,
                           std::span<const VkDescriptorBufferInfo> bindings,
                           std::span<const std::byte> constants, VkExtent3D groups,
                           std::span<const VKComputeOutput> outputs)
{
    if (bindings.empty() || bindings.size() > MaxComputeBindings)
    {
        throw std::invalid_argument("Invalid compute storage binding count");
    }
    for (const auto& output : outputs)
    {
        SynchronizeOutput(cmd, output, true);
    }

    pipeline.Bind(cmd);
    const auto layout = pipeline.GetPipelineLayout();

    VkWriteDescriptorSet writes[MaxComputeBindings]{};
    for (uint32_t i = 0; i < bindings.size(); ++i)
    {
        auto& write = writes[i];
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstBinding = i;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        write.pBufferInfo = &bindings[i];
    }
    vkCmdPushDescriptorSet(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0,
                           static_cast<uint32_t>(bindings.size()), writes);

    if (!constants.empty())
    {
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           static_cast<uint32_t>(constants.size()), constants.data());
    }
    vkCmdDispatch(cmd, groups.width, groups.height, groups.depth);

    for (const auto& output : outputs)
    {
        SynchronizeOutput(cmd, output, false);
    }
}
} // namespace toy
