#include "Render/VK/VKSwapchain.h"
#include <SDL3/SDL.h>
#include "Render/VK/VKUtil.h"
#include "Utils/Log.h"

namespace toy
{
bool VKSwapchain::Create(SDL_Window* window, bool vsync)
{
    if (mSwapchain)
    {
        return false;
    }
    if (CreateSwapchainAndViews(window, vsync) && CreateDepthForSwapchain())
    {
        return true;
    }
    Destroy();
    return false;
}

// サーフェスの対応範囲から画像形式、解像度、枚数を決め、各画像に描画用のビューを作る。
bool VKSwapchain::CreateSwapchainAndViews(SDL_Window* window, bool vsync)
{
    if (mContext.Device() == VK_NULL_HANDLE || mContext.PhysicalDevice() == VK_NULL_HANDLE || mContext.Surface() == VK_NULL_HANDLE || !window)
    {
        toy::LogError("[VKRenderer] CreateSwapchainAndViews failed: invalid state");
        return false;
    }

    int pixelW = 0;
    int pixelH = 0;
    SDL_GetWindowSizeInPixels(window, &pixelW, &pixelH);

    if (pixelW <= 0 || pixelH <= 0)
    {
        toy::LogError("[VKRenderer] CreateSwapchainAndViews: invalid window size %dx%d", pixelW, pixelH);
        return false;
    }

    const auto sc = toy::vkutil::QuerySwapchainSupport(mContext.PhysicalDevice(), mContext.Surface());
    if (sc.formats.empty() || sc.presentModes.empty())
    {
        toy::LogError("[VKRenderer] Swapchain support incomplete.");
        return false;
    }

    mSwapchainFormat = toy::vkutil::ChooseSurfaceFormat(sc.formats);
    const VkPresentModeKHR pm = toy::vkutil::ChoosePresentMode(sc.presentModes, /*vsync*/ vsync);
    mSwapchainExtent = toy::vkutil::ChooseExtent(sc.caps, pixelW, pixelH);

    if (mSwapchainExtent.width == 0 || mSwapchainExtent.height == 0)
    {
        toy::LogError("[VKRenderer] CreateSwapchainAndViews: invalid extent %ux%u (window=%dx%d)",
                      mSwapchainExtent.width, mSwapchainExtent.height, pixelW, pixelH);
        return false;
    }

    toy::LogDebug("[VKRenderer] CreateSwapchainAndViews: window=%dx%d extent=%ux%u",
                  pixelW, pixelH, mSwapchainExtent.width, mSwapchainExtent.height);

    uint32_t imageCount = sc.caps.minImageCount + 1;
    if (sc.caps.maxImageCount > 0 && imageCount > sc.caps.maxImageCount)
    {
        imageCount = sc.caps.maxImageCount;
    }

    VkSwapchainCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = mContext.Surface();
    sci.minImageCount = imageCount;
    sci.imageFormat = mSwapchainFormat.format;
    sci.imageColorSpace = mSwapchainFormat.colorSpace;
    sci.imageExtent = mSwapchainExtent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    const uint32_t qIdx[] = {mContext.GraphicsFamily(), mContext.PresentFamily()};
    if (mContext.GraphicsFamily() != mContext.PresentFamily())
    {
        sci.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        sci.queueFamilyIndexCount = 2;
        sci.pQueueFamilyIndices = qIdx;
    }
    else
    {
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.queueFamilyIndexCount = 0;
        sci.pQueueFamilyIndices = nullptr;
    }

    sci.preTransform = sc.caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = pm;
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = VK_NULL_HANDLE;

    VkResult vr = vkCreateSwapchainKHR(mContext.Device(), &sci, nullptr, &mSwapchain);
    if (vr != VK_SUCCESS || mSwapchain == VK_NULL_HANDLE)
    {
        toy::LogError("[VKRenderer] vkCreateSwapchainKHR failed: %d", static_cast<int>(vr));
        mSwapchain = VK_NULL_HANDLE;
        return false;
    }

    uint32_t scImgCount = 0;
    vr = vkGetSwapchainImagesKHR(mContext.Device(), mSwapchain, &scImgCount, nullptr);
    if (vr != VK_SUCCESS || scImgCount == 0)
    {
        toy::LogError("[VKRenderer] vkGetSwapchainImagesKHR(count) failed: %d", static_cast<int>(vr));
        return false;
    }

    mSwapchainImages.assign(scImgCount, VK_NULL_HANDLE);
    vr = vkGetSwapchainImagesKHR(mContext.Device(), mSwapchain, &scImgCount, mSwapchainImages.data());
    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKRenderer] vkGetSwapchainImagesKHR(list) failed: %d", static_cast<int>(vr));
        return false;
    }

    mSwapchainImages.resize(scImgCount);
    mImagesInFlight.Reset(scImgCount);

    // renderFinishedはswapchain image単位(EndFrame()参照)。
    mRenderFinishedByImage.assign(scImgCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < scImgCount; ++i)
    {
        VkSemaphoreCreateInfo semCI{};
        semCI.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(mContext.Device(), &semCI, nullptr, &mRenderFinishedByImage[i]) != VK_SUCCESS)
        {
            toy::LogError("[VKRenderer] vkCreateSemaphore(renderFinished) failed (index=%u)", i);

            mRenderFinishedByImage[i] = VK_NULL_HANDLE;
            return false;
        }
    }

    mSwapchainImageViews.assign(scImgCount, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < scImgCount; ++i)
    {
        VkImageViewCreateInfo iv{};
        iv.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        iv.image = mSwapchainImages[i];
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = mSwapchainFormat.format;
        iv.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        iv.subresourceRange.baseMipLevel = 0;
        iv.subresourceRange.levelCount = 1;
        iv.subresourceRange.baseArrayLayer = 0;
        iv.subresourceRange.layerCount = 1;

        vr = vkCreateImageView(mContext.Device(), &iv, nullptr, &mSwapchainImageViews[i]);
        if (vr != VK_SUCCESS || mSwapchainImageViews[i] == VK_NULL_HANDLE)
        {
            toy::LogError("[VKRenderer] vkCreateImageView failed: %d (index=%u)", static_cast<int>(vr), i);

            mSwapchainImageViews[i] = VK_NULL_HANDLE;
            return false;
        }
    }

    return true;
}

//--------------------------------------------------------------
// Depth for swapchain (唯一のdepth生成経路)
//--------------------------------------------------------------
bool VKSwapchain::CreateDepthForSwapchain()
{
    if (!mContext.PhysicalDevice() || !mContext.Device())
    {
        return false;
    }

    mDepthFormat = toy::vkutil::ChooseDepthFormat(mContext.PhysicalDevice());
    if (mDepthFormat == VK_FORMAT_UNDEFINED)
    {
        toy::LogError("[VKRenderer] ChooseDepthFormat returned UNDEFINED");
        return false;
    }

    DestroyDepthForSwapchain();

    if (!toy::vkutil::CreateImage2D(mContext.PhysicalDevice(), mContext.Device(), mSwapchainExtent.width, mSwapchainExtent.height,
                                    mDepthFormat, VK_IMAGE_TILING_OPTIMAL, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mDepthImage, mDepthMemory,
                                    VK_IMAGE_LAYOUT_UNDEFINED))
    {
        toy::LogError("[VKRenderer] CreateImage2D(depth) failed");
        return false;
    }

    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (toy::vkutil::HasStencilComponent(mDepthFormat))
    {
        aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    mDepthImageView = toy::vkutil::CreateImageView2D(mContext.Device(), mDepthImage, mDepthFormat, aspect);
    if (mDepthImageView == VK_NULL_HANDLE)
    {
        toy::LogError("[VKRenderer] CreateImageView2D(depth) failed");
        return false;
    }

    return true;
}

void VKSwapchain::DestroyDepthForSwapchain()
{
    if (!mContext.Device())
    {
        return;
    }

    if (mDepthImageView)
    {
        vkDestroyImageView(mContext.Device(), mDepthImageView, nullptr);
        mDepthImageView = VK_NULL_HANDLE;
    }
    if (mDepthImage)
    {
        vkDestroyImage(mContext.Device(), mDepthImage, nullptr);
        mDepthImage = VK_NULL_HANDLE;
    }
    if (mDepthMemory)
    {
        vkFreeMemory(mContext.Device(), mDepthMemory, nullptr);
        mDepthMemory = VK_NULL_HANDLE;
    }
}

void VKSwapchain::Destroy()
{
    if (mContext.Device() == VK_NULL_HANDLE)
    {
        return;
    }

    DestroyDepthForSwapchain();

    for (auto v : mSwapchainImageViews)
    {
        if (v)
        {
            vkDestroyImageView(mContext.Device(), v, nullptr);
        }
    }
    mSwapchainImageViews.clear();
    mSwapchainImages.clear();

    for (auto& s : mRenderFinishedByImage)
    {
        if (s != VK_NULL_HANDLE)
        {
            vkDestroySemaphore(mContext.Device(), s, nullptr);
        }
    }
    mRenderFinishedByImage.clear();
    mImagesInFlight.Reset(0);

    if (mSwapchain)
    {
        vkDestroySwapchainKHR(mContext.Device(), mSwapchain, nullptr);
        mSwapchain = VK_NULL_HANDLE;
    }
    mSwapchainExtent = {};
    mSwapchainFormat = {};
    mDepthFormat = VK_FORMAT_UNDEFINED;
}

} // namespace toy
