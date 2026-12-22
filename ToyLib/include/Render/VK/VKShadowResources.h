#pragma once
#include "Render/VK/VKDeviceContext.h"
#include "Render/VK/VKUniformSet.h"
#include <array>
#include "Render/FrameQueue.h"

namespace toy
{
struct VKShadowSceneUBO;

// カスケードごとに深度画像を持ち、影の書き込みとシーンからの読み取りを切り替える。
class VKShadowResources
{
public:
    explicit VKShadowResources(const VKDeviceContext& context) : mContext(context) {}
    VKShadowResources(const VKShadowResources&) = delete;
    VKShadowResources& operator=(const VKShadowResources&) = delete;
    static constexpr int Count = kShadowMapCount;

    bool Create(VkExtent2D extent, VkDescriptorPool pool, uint32_t frames,
                VkDescriptorSetLayout scene, VkDescriptorSetLayout samples);
    void Destroy();
    void InitializeLayouts(VkCommandBuffer cmd);
    void BeginWrite(VkCommandBuffer cmd, int index);
    void FinishWrite(VkCommandBuffer cmd, int index);
    void Upload(int index, uint32_t frame, const VKShadowSceneUBO& ubo);
    bool Ready() const { return mShadowCascades.size() == Count; }
    VkExtent2D Extent(int index = 0) const
    {
        return index < kShadowCascadeCountMax ? mShadowExtent : VkExtent2D{kSpotShadowSize, kSpotShadowSize};
    }
    VkFormat Format() const { return mShadowDepthFormat; }
    VkImageView View(int i) const { return mShadowCascades[i].depthView; }
    VkDescriptorSet SceneSet(int i, uint32_t frame) const { return mShadowUniform[i].GetSet(frame); }
    VkDescriptorSet SampleSet(uint32_t frame) const
    {
        return frame < mShadowMapSet.size() ? mShadowMapSet[frame] : VK_NULL_HANDLE;
    }

private:
    bool AllocateImages(uint32_t w, uint32_t h);
    bool CreateShadowSceneUBOAndSet(VkDescriptorSetLayout set0, uint32_t frameCount);
    bool CreateShadowSampleSet(VkDescriptorSetLayout set3, uint32_t frameCount);
    void UpdateShadowSampleSet();
    const VKDeviceContext& mContext;
    VkDescriptorPool mDescPool{};
    struct ShadowCascade
    {
        VkImage depthImg{};
        VkDeviceMemory depthMem{};
        VkImageView depthView{};
        bool sampled{};
    };
    VkExtent2D mShadowExtent{};
    VkFormat mShadowDepthFormat{};
    std::vector<ShadowCascade> mShadowCascades;
    VkSampler mShadowSampler{};
    std::array<VKUniformSet, Count> mShadowUniform;
    std::vector<VkDescriptorSet> mShadowMapSet;
};
}
