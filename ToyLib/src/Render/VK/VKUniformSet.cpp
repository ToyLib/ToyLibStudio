//======================================================================
// Render/VK/VKUniformSet.cpp
//======================================================================
#include "Render/VK/VKUniformSet.h"
#include "Render/VK/VKUtil.h"

#include <cstring>

namespace toy
{

// フレームごとに専用の領域を確保し、GPU が参照中の定数を次のフレームで上書きしないようにする。
bool VKUniformSet::Create(VkDevice device,
                          VkPhysicalDevice phys,
                          VkDescriptorPool pool,
                          VkDescriptorSetLayout layout,
                          size_t uboSize,
                          size_t frameCount)
{
    if (!device || !phys || !pool || layout == VK_NULL_HANDLE || uboSize == 0 || frameCount == 0)
    {
        return false;
    }

    mSize = uboSize;
    mMapped.assign(frameCount, nullptr);
    mUBO.assign(frameCount, VK_NULL_HANDLE);
    mMem.assign(frameCount, VK_NULL_HANDLE);
    mSet.assign(frameCount, VK_NULL_HANDLE);

    for (size_t i = 0; i < frameCount; ++i)
    {
        if (!vkutil::CreateBuffer_HostVisible(phys, device, static_cast<VkDeviceSize>(uboSize),
                                              VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, mUBO[i], mMem[i]))
        {
            Destroy(device, pool);
            return false;
        }

        void* mapped = nullptr;
        if (vkMapMemory(device, mMem[i], 0, uboSize, 0, &mapped) != VK_SUCCESS)
        {
            Destroy(device, pool);
            return false;
        }
        mMapped[i] = mapped;

        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;

        if (vkAllocateDescriptorSets(device, &ai, &mSet[i]) != VK_SUCCESS)
        {
            Destroy(device, pool);
            return false;
        }

        vkutil::WriteDesc_UBO(device, mSet[i], /*binding=*/0, mUBO[i], static_cast<VkDeviceSize>(uboSize));
    }

    return true;
}

void VKUniformSet::Destroy(VkDevice device, VkDescriptorPool pool)
{
    if (device)
    {
        if (pool != VK_NULL_HANDLE)
        {
            for (auto& set : mSet)
            {
                if (set != VK_NULL_HANDLE)
                {
                    vkFreeDescriptorSets(device, pool, 1, &set);
                }
            }
        }

        for (size_t i = 0; i < mUBO.size(); ++i)
        {
            if (mUBO[i] != VK_NULL_HANDLE)
            {
                vkDestroyBuffer(device, mUBO[i], nullptr);
            }
            if (mMem[i] != VK_NULL_HANDLE)
            {
                if (mMapped[i])
                {
                    vkUnmapMemory(device, mMem[i]);
                }
                vkFreeMemory(device, mMem[i], nullptr);
            }
        }
    }

    mMapped.clear();
    mSize = 0;
    mUBO.clear();
    mMem.clear();
    mSet.clear();
}

void VKUniformSet::Upload(VkDevice device, uint32_t frameIndex, const void* data, size_t size) const
{
    if (device && frameIndex < mMapped.size() && data && size <= mSize)
    {
        std::memcpy(mMapped[frameIndex], data, size);
    }
}

VkDescriptorSet VKUniformSet::GetSet(uint32_t frameIndex) const
{
    if (frameIndex >= mSet.size())
    {
        return VK_NULL_HANDLE;
    }
    return mSet[frameIndex];
}

} // namespace toy
