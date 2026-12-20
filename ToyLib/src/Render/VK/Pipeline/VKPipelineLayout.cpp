#include "VKPipelineLayout.h"
#include "Utils/Log.h"
#include <algorithm>

namespace toy::vkutil
{
bool CreatePipelineLayout(VkDevice device, const std::vector<VKDescriptorSetLayoutDesc>& sets,
                          std::optional<uint32_t> pushSet, const std::vector<VKPushConstantDesc>& constants,
                          VkPipelineLayout& layout, std::vector<VkDescriptorSetLayout>& handles)
{
    // 配列の添字がシェーダーの set 番号になる。例えば set 0 と 2 だけを使う場合も
    // 配列は 3 要素必要で、set 1 には binding が空の有効なレイアウトを作る。
    size_t count = 0;
    for (const auto& set : sets)
    {
        count = std::max(count, size_t(set.set) + 1);
    }

    handles.resize(count, VK_NULL_HANDLE);
    std::vector<VkDescriptorSetLayoutBinding> bindings;
    for (size_t index = 0; index < count; ++index)
    {
        bindings.clear();
        for (const auto& set : sets)
        {
            if (set.set != index)
            {
                continue;
            }
            for (const auto& b : set.bindings)
            {
                bindings.push_back({b.binding, b.type, b.count, b.stages, nullptr});
            }
        }

        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        // コマンド記録時に直接書き込むセットだけに Push Descriptor を有効化する。
        if (pushSet == index)
        {
            info.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT;
        }
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        VkDescriptorSetLayout handle = VK_NULL_HANDLE;
        const auto result = vkCreateDescriptorSetLayout(device, &info, nullptr, &handle);
        if (result != VK_SUCCESS)
        {
            LogError("vkCreateDescriptorSetLayout failed: %d (set=%zu)", int(result), index);
            return false;
        }
        handles[index] = handle;
    }

    std::vector<VkPushConstantRange> ranges;
    ranges.reserve(constants.size());
    for (const auto& pc : constants)
    {
        ranges.push_back({pc.stages, pc.offset, pc.size});
    }

    VkPipelineLayoutCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    info.setLayoutCount = static_cast<uint32_t>(handles.size());
    info.pSetLayouts = handles.data();
    info.pushConstantRangeCount = static_cast<uint32_t>(ranges.size());
    info.pPushConstantRanges = ranges.data();
    VkPipelineLayout created = VK_NULL_HANDLE;
    const auto result = vkCreatePipelineLayout(device, &info, nullptr, &created);
    if (result != VK_SUCCESS)
    {
        LogError("vkCreatePipelineLayout failed: %d", int(result));
        return false;
    }
    layout = created;
    return true;
}

void DestroyPipelineLayout(VkDevice device, VkPipelineLayout& layout,
                           std::vector<VkDescriptorSetLayout>& handles)
{
    if (layout)
    {
        vkDestroyPipelineLayout(device, layout, nullptr);
    }
    layout = VK_NULL_HANDLE;
    for (auto handle : handles)
    {
        if (handle)
        {
            vkDestroyDescriptorSetLayout(device, handle, nullptr);
        }
    }
    handles.clear();
}
}
