//=============================================================================
// VKUniformSet
//  フレームごとに UBO と対応するディスクリプタセットを確保する。
//  ワールド、UI、空、影、キャプチャなど、用途ごとに別のインスタンスを使う。
//=============================================================================
#pragma once

#include <vulkan/vulkan.h>

#include <cstddef>
#include <vector>

namespace toy
{

// フレームごとに UBO と対応するディスクリプタセットを持ち、更新先をフレーム番号で選ぶ。
class VKUniformSet
{
public:
    // device/phys から frameCount ぶんの host-visible UBO を作り、
    // pool から layout の DescriptorSet を確保して binding=0 (UBO) に書き込む。
    bool Create(VkDevice device,
                VkPhysicalDevice phys,
                VkDescriptorPool pool,
                VkDescriptorSetLayout layout,
                size_t uboSize,
                size_t frameCount);

    // UBO(Buffer/Memory)とDescriptorSetを破棄する。
    // pool がまだ有効なうちに呼ぶこと（DescriptorPool破棄後に呼ぶ場合は
    // pool=VK_NULL_HANDLE を渡す＝vkFreeDescriptorSetsをスキップする）。
    void Destroy(VkDevice device, VkDescriptorPool pool);

    // frameIndex 番目の UBO に data を書き込む（常時マップした領域へコピー）。
    void Upload(VkDevice device, uint32_t frameIndex, const void* data, size_t size) const;

    VkDescriptorSet GetSet(uint32_t frameIndex) const;

    bool IsCreated() const
    {
        return !mUBO.empty();
    }

    size_t FrameCount() const
    {
        return mUBO.size();
    }

private:
    size_t mSize {};
    std::vector<void*> mMapped;
    std::vector<VkBuffer> mUBO;
    std::vector<VkDeviceMemory> mMem;
    std::vector<VkDescriptorSet> mSet;
};

} // namespace toy
