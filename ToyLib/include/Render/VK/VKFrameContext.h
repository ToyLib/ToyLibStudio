#pragma once
#include "Render/VK/VKSwapchain.h"
#include <memory>
#include <vector>

namespace toy
{
class VertexArray;

// フレームの開始からコマンド送信・提示までの同期を管理する。
// フレーム単位の作業領域と、取得したスワップチェーン画像の番号は別々に管理する。
class VKFrameContext
{
public:
    VKFrameContext(const VKDeviceContext& context, VKSwapchain& screen)
        : mContext(context), mScreen(screen) {}
    VKFrameContext(const VKFrameContext&) = delete;
    VKFrameContext& operator=(const VKFrameContext&) = delete;

    enum class Result { Success, Skip, Recreate, Fatal };
    bool Initialize();
    void Shutdown();
    Result Begin(float& waitMs);
    Result End(float& waitMs, bool& submitted);
    bool Recording() const { return mRecording; }
    uint32_t Index() const { return mFrameIndex; }
    uint32_t ImageIndex() const { return mImageIndex; }
    uint32_t Count() const { return static_cast<uint32_t>(mFrames.size()); }
    VkCommandPool Pool() const { return mCommandPool; }
    VkCommandBuffer Commands() const { return mFrames.empty() ? VK_NULL_HANDLE : mFrames[mFrameIndex].cmd; }
    void KeepGeometry(const std::shared_ptr<VertexArray>& geometry)
    {
        if (mRecording)
        {
            mFrames[mFrameIndex].geometry.push_back(geometry);
        }
    }
    void SampleCounter(VkCommandBuffer cmd, VkBuffer source, VkDeviceSize offset,
                       std::weak_ptr<uint32_t> result);

private:
    bool CreateCommandPoolAndBuffers();
    bool CreateSyncObjects();
    const VKDeviceContext& mContext;
    VKSwapchain& mScreen;
    bool mRecording{};
    bool mSuboptimal{};
    VkCommandPool mCommandPool { VK_NULL_HANDLE };

    struct FrameSync
    {
        VkCommandBuffer cmd        { VK_NULL_HANDLE };
        VkSemaphore imageAvailable { VK_NULL_HANDLE };
        uint64_t submission{};
        VkFence inFlight           { VK_NULL_HANDLE };
        std::vector<std::shared_ptr<VertexArray>> geometry;
        struct Counter
        {
            VkBuffer buffer{};
            VkDeviceMemory memory{};
            std::weak_ptr<uint32_t> result;
        };
        std::vector<Counter> counters;
        size_t usedCounters{};
    };

    std::vector<FrameSync> mFrames;
    uint32_t mFrameIndex        { 0 };
    uint32_t mImageIndex        { 0 };
};
}
