#pragma once
#include "Render/VK/VKUniformSet.h"
#include <array>

namespace toy
{
class VKDeviceContext;
struct VKSceneUBO;

// シーンを別の視点からテクスチャに描くための Vulkan リソースを管理する。
class VKSceneCaptureResources
{
public:
    static constexpr uint32_t Capacity = 8;
    VKSceneCaptureResources() = default;
    VKSceneCaptureResources(const VKSceneCaptureResources&) = delete;
    VKSceneCaptureResources& operator=(const VKSceneCaptureResources&) = delete;

    bool Create(const VKDeviceContext& context, VkDescriptorPool pool,
                VkDescriptorSetLayout layout, uint32_t frames);
    void Destroy();
    void BeginFrame() { mNext = 0; }
    bool Active() const { return mActive < Capacity; }

    // キャプチャの記録が終わっても GPU が同じ uniform を読み続ける可能性がある。
    // Slot を抜けると使用中の印だけを外し、番号は次の BeginFrame まで再利用しない。
    class Slot
    {
    public:
        explicit Slot(VKSceneCaptureResources& owner) : mOwner(owner)
        {
            if (!owner.Active() && owner.mNext < Capacity)
            {
                owner.mActive = owner.mNext++;
                mAcquired = true;
            }
        }
        Slot(const Slot&) = delete;
        Slot& operator=(const Slot&) = delete;
        ~Slot()
        {
            if (mAcquired)
            {
                mOwner.mActive = Capacity;
            }
        }
        explicit operator bool() const { return mAcquired; }
    private:
        VKSceneCaptureResources& mOwner;
        bool mAcquired{};
    };

    void Upload(uint32_t frame, const VKSceneUBO& ubo);
    VkDescriptorSet Set(uint32_t frame) const
    {
        return Active() ? mUniform[mActive].GetSet(frame) : VK_NULL_HANDLE;
    }

private:
    VkDevice mDevice{};
    VkDescriptorPool mPool{};
    std::array<VKUniformSet, Capacity> mUniform;
    uint32_t mNext{};
    uint32_t mActive{Capacity};
};
}
