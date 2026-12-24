//======================================================================
// Render/VK/VKRenderer_Frame.cpp
//  VKFrameContext の開始・終了に合わせて描画先を選択し、Compute を記録する。
//  スワップチェーンの再作成時には、深度画像や描画パイプラインなどの依存リソースも更新する。
//======================================================================
#include "../RenderGraph.h"
#include "Graphics/VisualComponent.h"
#include "Utils/Log.h"
#include "Render/VK/VKRenderer.h"
#include "VKGpuProfiler.h"

#include "Render/VK/VKUtil.h"

#include <stdexcept>

namespace toy
{

void VKRenderer::BeginResourceUpdates()
{
    mContext.Uploads().SetAccepting(true);
}

void VKRenderer::EndResourceUpdates()
{
    // Dirty text must be ready before the first capture, even when paused.
    for (auto* visual : mVisualComps)
    {
        if (visual && visual->IsVisible())
        {
            visual->PrepareFrameResources();
        }
    }
    mContext.Uploads().SetAccepting(false);
}

// 表示面の実サイズと描画先を照合し、必要な再作成を終えてからフレームの記録を始める。
bool VKRenderer::BeginFrame()
{
    // 画面が未作成でもここでは抜けない。再作成に失敗した直後は空になるので、
    //   抜けてしまうと二度と作り直せなくなる。
    if (mContext.Device() == VK_NULL_HANDLE || mFrame.Count() == 0)
    {
        return false;
    }

    // EndFrame()のvkQueueSubmit等が一度失敗すると、そのフレームのfenceは
    //   リセットされたままGPUからsignalされることが無くなる。以前はここで
    //   毎フレームUINT64_MAXのvkWaitForFencesに入り、エラーも出さずに
    //   アプリごとフリーズしていた。mDeviceLostが立ったら即座に諦める。
    if (mDeviceLost || mFrame.Recording())
    {
        return false;
    }

    //---------------------------------------------------------
    // swapchain recreate
    //  macOSではウィンドウを縮めると、SDLのリサイズイベントを処理する前に
    //    CAMetalLayerのdrawableが先に小さくなることがある。古いサイズの
    //    renderArea/depthのまま描くとMetalがassertで落ちるので、
    //    イベントに頼らず毎フレームsurfaceの実サイズと突き合わせる。
    //---------------------------------------------------------
    VkSurfaceCapabilitiesKHR caps{};
    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(mContext.PhysicalDevice(), mContext.Surface(), &caps) == VK_SUCCESS)
    {
        const VkExtent2D cur = caps.currentExtent;

        // 最小化などでサイズ0の間は作り直せないので、何も壊さずにスキップする
        if (cur.width == 0 || cur.height == 0)
        {
            return false;
        }

        if (cur.width != UINT32_MAX &&
            (cur.width != mScreen.Extent().width || cur.height != mScreen.Extent().height))
        {
            mNeedRecreateSwapchain = true;
        }
    }

    if (mScreen.Handle() == VK_NULL_HANDLE)
    {
        mNeedRecreateSwapchain = true;
    }

    if (mNeedRecreateSwapchain)
    {
        if (!RecreateSwapchain())
        {
            return false;
        }
        mNeedRecreateSwapchain = false;
    }

    // Prepare all targets before acquiring an image, so failure can safely skip a frame.
    if (mGraph->Has(render::Image::Scene) &&
        !mPostResources.Prepare(mContext.Device(), mScreen.Extent(), mScreen.ColorFormat(),
                                mGraph->Has(render::Image::Mid), mPipelines, mShaderPath))
    {
        toy::LogError("[VKRenderer] Post effect preparation failed");
        return false;
    }

    const auto result = mFrame.Begin(mFrameWaitTimeMs);
    if (result != VKFrameContext::Result::Success)
    {
        mNeedRecreateSwapchain = result == VKFrameContext::Result::Recreate;
        mDeviceLost = result == VKFrameContext::Result::Fatal;
        return false;
    }

    if (mSkinnedSlotCursor.size() != mFrame.Count())
    {
        mSkinnedSlotCursor.resize(mFrame.Count(), 0);
    }

    mBoundPipeline = VK_NULL_HANDLE;
    mBoundSets = {};
    mBoundVertices = {};
    mBoundIndex = VK_NULL_HANDLE;
    mPaletteSlots.clear();
    mSkinnedSlotCursor[mFrame.Index()] = 0;
    BeginGeometryFrame(mFrame.Index());

    mCapture.BeginFrame();

    mActiveColorImage = VK_NULL_HANDLE;

    // 背景と前景 UI が同じ画面座標の投影を使う。
    UpdateSceneUBO_UI(Matrix4::CreateSimpleViewProj(mScreenWidth, mScreenHeight));

    //---------------------------------------------------------
    // Compute updates before rendering
    static_cast<VKGpuProfiler&>(*mProfiler).Begin(mFrame);
    const bool timePreparation = !mProfiler->Profile().graphicsPassesOnly;
    if (mContext.Uploads().Pending())
    {
        const bool uploadTimed = timePreparation && mProfiler->BeginPass("Upload");
        mContext.Uploads().Record(mFrame.Commands());
        if (uploadTimed)
        {
            mProfiler->EndPass();
        }
    }
    if (!mComputeQueue.Empty())
    {
        const bool timed = timePreparation && mProfiler->BeginPass("Compute");
        mComputeQueue.RecordAll(mFrame.Commands());

        //---------------------------------------------------------
        // compute -> graphics barrier
        //---------------------------------------------------------
        toy::vkutil::CmdMemoryBarrier(mFrame.Commands(),
            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
            VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT);

        if (timed)
        {
            mProfiler->EndPass();
        }
    }
    return true;
}

void VKRenderer::EndFrame()
{
    if (!mFrame.Recording())
    {
        return;
    }
    bool submitted = false;
    const auto result = mFrame.End(mFrameWaitTimeMs, submitted);
    if (submitted)
    {
        static_cast<VKGpuProfiler&>(*mProfiler).Submitted();
    }
    if (result == VKFrameContext::Result::Recreate)
    {
        mNeedRecreateSwapchain = true;
    }
    if (result == VKFrameContext::Result::Fatal)
    {
        mDeviceLost = true;
    }
}

bool VKRenderer::CreateScreen()
{
    if (!mScreen.Create(mWindow, mVSync))
    {
        return false;
    }
    const auto extent = mScreen.Extent();
    mScreenWidth = static_cast<float>(extent.width);
    mScreenHeight = static_cast<float>(extent.height);
    return true;
}

bool VKRenderer::RecreateSwapchain()
{
    if (mContext.Device() == VK_NULL_HANDLE)
    {
        return false;
    }

    if (!mContext.WaitIdle())
    {
        mDeviceLost = true;
        return false;
    }

    mShadow.Destroy();
    mScreen.Destroy();
    if (!CreateScreen())
    {
        return false;
    }
    if (!BuildDefaultPipelines())
    {
        mScreen.Destroy();
        return false;
    }

    if (!CreateShadowResources() || !BuildShadowPipelinesOnly())
    {
        mShadow.Destroy();
        mScreen.Destroy();
        return false;
    }

    ++mSwapchainGeneration;
    return true;
}

VKRenderer::OverlayDevice VKRenderer::GetOverlayDevice() const
{
    if (!mScreen.Handle() || !mFrame.Count() || mDeviceLost)
    {
        return {};
    }
    return {mContext.Instance(), mContext.PhysicalDevice(), mContext.Device(), mContext.GraphicsFamily(), mContext.GraphicsQueue(),
            mScreen.ImageCount(), mFrame.Count(),
            mScreen.ColorFormat(), mScreen.DepthFormat(), mSwapchainGeneration};
}

VKRenderer::OverlayFrame VKRenderer::GetOverlayFrame() const
{
    if (!mFrame.Recording() || !mScreen.Handle() || !mActiveColorImage ||
        mActiveColorImage != mScreen.Image(mFrame.ImageIndex()) || mIsDrawingCapture || mDeviceLost)
    {
        return {};
    }
    return {GetCurrentCommandBuffer(), mScreen.ColorFormat(), mScreen.DepthFormat(), mSwapchainGeneration};
}

//--------------------------------------------------------------
// One-time command helpers
//--------------------------------------------------------------
VkCommandBuffer VKRenderer::BeginOneTimeCommands()
{
    return vkutil::BeginOneTime(mContext.Device(), mFrame.Pool());
}

void VKRenderer::SampleCounter(VkCommandBuffer cmd, VkBuffer source, VkDeviceSize offset,
                               std::weak_ptr<uint32_t> result)
{
    mFrame.SampleCounter(cmd, source, offset, result);
}

void VKRenderer::FinishComputeForReadback()
{
    auto cmd = BeginOneTimeCommands();
    if (!cmd)
    {
        throw std::runtime_error("Cannot record compute snapshot");
    }
    // This one-time command buffer is outside the frame's timestamp range.
    // CopyRGBA8 jobs may use a newly created texture before the next Draw.
    auto& uploads = mContext.Uploads();
    const bool flush = uploads.Pending();
    if (flush)
    {
        uploads.Record(cmd);
    }
    mComputeQueue.RecordAll(cmd);
    toy::vkutil::CmdMemoryBarrier(cmd,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    if (!EndOneTimeCommands(cmd))
    {
        if (flush)
        {
            uploads.DiscardRecording();
        }
        throw std::runtime_error("Compute snapshot did not complete");
    }
    if (flush)
    {
        uploads.FinishedImmediate();
    }
}

bool VKRenderer::EndOneTimeCommands(VkCommandBuffer cmd)
{
    const auto result = vkutil::FinishOneTime(mContext.Device(), mFrame.Pool(), mContext.GraphicsQueue(), cmd);
    if (result != VK_SUCCESS)
    {
        toy::LogError("[VKRenderer] One-time command failed: %d", static_cast<int>(result));
        mDeviceLost = true;
    }
    return result == VK_SUCCESS;
}

} // namespace toy
