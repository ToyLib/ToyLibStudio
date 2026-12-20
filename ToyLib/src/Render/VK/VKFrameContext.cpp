#include "Render/VK/VKFrameContext.h"
#include "Render/VK/VKUtil.h"
#include "Utils/Log.h"
#include <SDL3/SDL.h>
#include <stdexcept>

namespace toy
{
bool VKFrameContext::Initialize()
{
    if (!CreateCommandPoolAndBuffers() || !CreateSyncObjects())
    {
        Shutdown();
        return false;
    }
    mContext.PublishCommandPool(mCommandPool);
    return true;
}

bool VKFrameContext::CreateCommandPoolAndBuffers()
{
    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.queueFamilyIndex = mContext.GraphicsFamily();
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkResult vr = vkCreateCommandPool(mContext.Device(), &pci, nullptr, &mCommandPool);
    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkCreateCommandPool failed: %d", static_cast<int>(vr));
        return false;
    }

    const uint32_t kFrames = 2;
    mFrames.resize(kFrames);

    std::vector<VkCommandBuffer> cmds(kFrames, VK_NULL_HANDLE);

    VkCommandBufferAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    ai.commandPool = mCommandPool;
    ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    ai.commandBufferCount = kFrames;

    vr = vkAllocateCommandBuffers(mContext.Device(), &ai, cmds.data());
    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkAllocateCommandBuffers failed: %d", static_cast<int>(vr));
        return false;
    }

    for (uint32_t i = 0; i < kFrames; ++i)
    {
        mFrames[i].cmd = cmds[i];
    }

    return true;
}

bool VKFrameContext::CreateSyncObjects()
{
    VkSemaphoreCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (auto& f : mFrames)
    {
        if (vkCreateSemaphore(mContext.Device(), &sci, nullptr, &f.imageAvailable) != VK_SUCCESS ||
            vkCreateFence(mContext.Device(), &fci, nullptr, &f.inFlight) != VK_SUCCESS)
        {
            toy::LogError("[VKFrameContext] Create sync objects failed.");
            return false;
        }
    }

    return true;
}

void VKFrameContext::Shutdown()
{
    for (auto& f : mFrames)
    {
        if (mContext.Device())
        {
            for (const auto& counter : f.counters)
            {
                vkDestroyBuffer(mContext.Device(), counter.buffer, nullptr);
                vkFreeMemory(mContext.Device(), counter.memory, nullptr);
            }
            if (f.imageAvailable)
            {
                vkDestroySemaphore(mContext.Device(), f.imageAvailable, nullptr);
            }
            if (f.inFlight)
            {
                vkDestroyFence(mContext.Device(), f.inFlight, nullptr);
            }
        }
        f.imageAvailable = VK_NULL_HANDLE;
        f.inFlight = VK_NULL_HANDLE;
        f.cmd = VK_NULL_HANDLE;
    }
    mFrames.clear();

    // Command pool
    if (mContext.Device() && mCommandPool)
    {
        mContext.PublishCommandPool(nullptr);
        vkDestroyCommandPool(mContext.Device(), mCommandPool, nullptr);
        mCommandPool = VK_NULL_HANDLE;
    }

    mFrameIndex = mImageIndex = 0;
    mRecording = false;
}

// 再利用するフレームの完了を待って画像を取得し、記録を開始できるか、再作成や停止が必要かを返す。
VKFrameContext::Result VKFrameContext::Begin(float& waitMs)
{
    FrameSync& frame = mFrames[mFrameIndex];

    //---------------------------------------------------------
    // wait previous frame
    //  UINT64_MAX(無限待ち)ではなく有限タイムアウトにし、fenceが
    //    二度とsignalされない状態になっても即座に検知できるようにする。
    //
    //  この区間(fence待ち〜image acquire完了)はVsync待ちを含むため、
    //    Application側のRenderTimeMs計測から除外できるよう、
    //    かかった時間をwaitMsに記録しておく。
    //---------------------------------------------------------
    Uint64 waitBegin = SDL_GetPerformanceCounter();

    constexpr uint64_t kFenceTimeoutNs = 5'000'000'000ULL; // 5秒
    VkResult wr = vkWaitForFences(mContext.Device(), 1, &frame.inFlight, VK_TRUE, kFenceTimeoutNs);

    if (wr != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkWaitForFences failed/timeout: %d -- treating device as lost, halting VK rendering.",
                      static_cast<int>(wr));
        return Result::Fatal;
    }

    mContext.Uploads().Completed(frame.submission);
    mContext.Retirement()->Completed(frame.submission);

    // フェンスを別の画像に再利用する前に、完了した送信との対応を解除する。
    mScreen.ForgetFence(frame.inFlight);

    // The normal frame fence covers these copies, including the last frame before pause.
    for (size_t i=0; i<frame.usedCounters; ++i)
    {
        const auto& counter = frame.counters[i];
        if (auto result = counter.result.lock())
        {
            void* data{};
            if (vkMapMemory(mContext.Device(), counter.memory, 0, sizeof(uint32_t), 0, &data)==VK_SUCCESS)
            {
                *result = *static_cast<const uint32_t*>(data);
                vkUnmapMemory(mContext.Device(), counter.memory);
            }
        }
    }
    frame.usedCounters = 0;
    frame.geometry.clear();

    //---------------------------------------------------------
    // acquire swapchain image
    //---------------------------------------------------------
    VkResult ar = vkAcquireNextImageKHR(mContext.Device(), mScreen.Handle(),
                                        1000000000, // 1秒 timeout
                                        frame.imageAvailable, VK_NULL_HANDLE, &mImageIndex);

    if (ar == VK_ERROR_OUT_OF_DATE_KHR)
    {
        return Result::Recreate;
    }
    if (ar == VK_TIMEOUT || ar == VK_NOT_READY)
    {
        return Result::Skip;
    }
    mSuboptimal = ar == VK_SUBOPTIMAL_KHR;

    if (ar != VK_SUCCESS && ar != VK_SUBOPTIMAL_KHR)
    {
        toy::LogError("[VKFrameContext] vkAcquireNextImageKHR failed: %d", static_cast<int>(ar));
        return Result::Fatal;
    }

    //---------------------------------------------------------
    // image in flight check
    //---------------------------------------------------------
    if (mImageIndex >= mScreen.ImageCount())
    {
        toy::LogError("[VKFrameContext] Acquired image index out of range: %u", mImageIndex);
        return Result::Fatal;
    }
    auto& imageFence = mScreen.ImageFence(mImageIndex);
    if (imageFence != VK_NULL_HANDLE)
    {
        VkResult iwr = vkWaitForFences(mContext.Device(), 1, &imageFence, VK_TRUE, kFenceTimeoutNs);

        if (iwr != VK_SUCCESS)
        {
            toy::LogError("[VKFrameContext] image fence wait failed/timeout: %d -- treating device as lost, halting VK rendering.",
                          static_cast<int>(iwr));
            return Result::Fatal;
        }
        imageFence = VK_NULL_HANDLE;
    }

    Uint64 waitEnd = SDL_GetPerformanceCounter();
    waitMs = static_cast<float>((waitEnd - waitBegin) * 1000.0
                        / static_cast<double>(SDL_GetPerformanceFrequency()));

    //---------------------------------------------------------
    // reset command buffer
    //---------------------------------------------------------
    VkResult cr = vkResetCommandBuffer(frame.cmd, 0);
    if (cr != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkResetCommandBuffer failed");
        return Result::Fatal;
    }

    //---------------------------------------------------------
    // begin command buffer
    //---------------------------------------------------------
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult br = vkBeginCommandBuffer(frame.cmd, &bi);
    if (br != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkBeginCommandBuffer failed");
        return Result::Fatal;
    }

    mContext.Retirement()->BeginRecording();
    mRecording = true;
    return Result::Success;
}

// 記録したコマンドを送信し、取得済みの画像を提示する。送信と提示では同期に使う単位が異なる。
VKFrameContext::Result VKFrameContext::End(float& waitMs, bool& submitted)
{
    submitted = false;
    mRecording = false;
    FrameSync& frame = mFrames[mFrameIndex];
    VkSemaphore renderFinished = mScreen.RenderFinished(mImageIndex);

    VkResult er = vkEndCommandBuffer(frame.cmd);
    if (er != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkEndCommandBuffer failed");
        mContext.Uploads().DiscardRecording();
        mContext.Retirement()->DiscardRecording();
        return Result::Fatal;
    }

    //---------------------------------------------------------
    // submit
    //  signal側は「swapchain image単位」のセマフォを使う（frame単位だと
    //    presentがまだそのセマフォを使用中の状態で次のsubmitがsignalし直して
    //    しまう可能性があるため。frame数とimage数が異なる/acquireの順序が
    //    ラウンドロビンでない場合に発生し得る）。
    //---------------------------------------------------------

    //---------------------------------------------------------
    // reset fence (直前にリセット: submit 直前が推奨パターン)
    //---------------------------------------------------------
    VkResult rr = vkResetFences(mContext.Device(), 1, &frame.inFlight);
    if (rr != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkResetFences failed: %d", static_cast<int>(rr));
        mContext.Uploads().DiscardRecording();
        mContext.Retirement()->DiscardRecording();
        return Result::Fatal;
    }

    VkResult sr = vkutil::SubmitCommands(mContext.GraphicsQueue(), frame.cmd, frame.inFlight, frame.imageAvailable, renderFinished);

    if (sr != VK_SUCCESS)
    {
        // ここでfenceは既にreset済み(unsignaled)だが、submit失敗により
        //   GPUからsignalされることは無くなった。以前はここでmDeviceLostを
        //   立てていなかったため、次フレームのBeginFrame()がこのfenceを
        //   UINT64_MAXで待ち続け、エラーも出さずにアプリごとフリーズしていた。
        toy::LogError("[VKFrameContext] vkQueueSubmit2 failed: %d -- treating device as lost, halting VK rendering.",
                      static_cast<int>(sr));
        mContext.Uploads().DiscardRecording();
        mContext.Retirement()->DiscardRecording();
        return Result::Fatal;
    }

    //---------------------------------------------------------
    // 送信に成功した画像だけを追跡する。提示完了の同期は画像ごとのセマフォが担う。
    submitted = true;
    frame.submission = mContext.Retirement()->Submitted();
    mContext.Uploads().Submitted(frame.submission);
    mScreen.ImageFence(mImageIndex) = frame.inFlight;

    //---------------------------------------------------------
    // present
    //---------------------------------------------------------
    VkPresentInfoKHR pi{};
    pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;

    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &renderFinished;

    pi.swapchainCount = 1;
    const auto swapchain = mScreen.Handle();
    pi.pSwapchains = &swapchain;
    pi.pImageIndices = &mImageIndex;

    // Present 中にも待ちが発生し得るため、BeginFrame 側と合算して描画時間から除く。
    Uint64 presentBegin = SDL_GetPerformanceCounter();

    VkResult pr = vkQueuePresentKHR(mContext.PresentQueue(), &pi);

    Uint64 presentEnd = SDL_GetPerformanceCounter();
    waitMs += static_cast<float>((presentEnd - presentBegin) * 1000.0
                        / static_cast<double>(SDL_GetPerformanceFrequency()));

    // 送信済みのスロットは提示結果にかかわらず進める。
    mFrameIndex = (mFrameIndex + 1) % Count();
    if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR)
    {
        return Result::Recreate;
    }
    if (pr != VK_SUCCESS)
    {
        toy::LogError("[VKFrameContext] vkQueuePresentKHR failed: %d", static_cast<int>(pr));
        return Result::Fatal;
    }
    return mSuboptimal ? Result::Recreate : Result::Success;
}

void VKFrameContext::SampleCounter(VkCommandBuffer cmd, VkBuffer source, VkDeviceSize offset,
                               std::weak_ptr<uint32_t> result)
{
    if (result.expired())
    {
        return;
    }
    auto& frame = mFrames.at(mFrameIndex);
    if (frame.usedCounters == frame.counters.size())
    {
        FrameSync::Counter slot{};
        if (!vkutil::CreateBuffer_HostVisible(mContext.PhysicalDevice(), mContext.Device(), sizeof(uint32_t),
                VK_BUFFER_USAGE_TRANSFER_DST_BIT, slot.buffer, slot.memory))
        {
            throw std::runtime_error("Cannot allocate compute counter");
        }
        frame.counters.push_back(slot);
    }
    auto& slot = frame.counters[frame.usedCounters++];
    slot.result = result;
    toy::vkutil::CmdMemoryBarrier(cmd,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferCopy copy{offset, 0, sizeof(uint32_t)};
    vkCmdCopyBuffer(cmd, source, slot.buffer, 1, &copy);
    toy::vkutil::CmdMemoryBarrier(cmd,
        VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
}

}
