//======================================================================
// Render/VK/VKRenderer_BaseMap.cpp
//======================================================================
#include "Utils/Log.h"
#include "Render/VK/VKRenderer.h"

#include "Asset/Material/Texture.h"
#include "Render/VK/VKTextureGPU.h"
#include "Render/VK/VKUtil.h"

#include <cstring>

namespace toy
{

bool VKRenderer::PushBaseMap(VkCommandBuffer cmd, VkPipelineLayout layout, const Texture* texture) const
{
    VkDescriptorImageInfo image{mFallbackWhiteSampler, mFallbackWhiteView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    if (texture)
    {
        const auto* gpu = dynamic_cast<const VKTextureGPU*>(texture->GetGPU());
        if (!gpu)
        {
            return false;
        }
        image.sampler = gpu->GetSampler();
        image.imageView = gpu->GetImageView();
    }
    if (!image.sampler || !image.imageView)
    {
        return false;
    }

    vkutil::CmdPushSampledImage(cmd, layout, 1, image);
    return true;
}

// テクスチャを指定しない描画でも有効なサンプラー入力を渡せるよう、白一色の画像を GPU に用意する。
bool VKRenderer::CreateFallbackWhiteTexture()
{
    if (!mContext.Device() || !mContext.PhysicalDevice())
    {
        return false;
    }
    if (mFallbackWhiteImg != VK_NULL_HANDLE && mFallbackWhiteView != VK_NULL_HANDLE &&
        mFallbackWhiteSampler != VK_NULL_HANDLE)
    {
        return true;
    }

    DestroyFallbackWhiteTexture();

    const uint32_t w = 1;
    const uint32_t h = 1;
    const uint32_t pixel = 0xFFFFFFFFu;

    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;

    if (!toy::vkutil::CreateBuffer_HostVisible(mContext.PhysicalDevice(), mContext.Device(), sizeof(uint32_t),
                                               VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging, stagingMem))
    {
        toy::LogError("[VKRenderer] CreateFallbackWhiteTexture: staging buffer create failed");
        return false;
    }

    void* mapped = nullptr;
    if (vkMapMemory(mContext.Device(), stagingMem, 0, sizeof(uint32_t), 0, &mapped) != VK_SUCCESS)
    {
        vkDestroyBuffer(mContext.Device(), staging, nullptr);
        vkFreeMemory(mContext.Device(), stagingMem, nullptr);
        return false;
    }
    std::memcpy(mapped, &pixel, sizeof(uint32_t));
    vkUnmapMemory(mContext.Device(), stagingMem);

    if (!toy::vkutil::CreateImage2D(mContext.PhysicalDevice(), mContext.Device(), w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TILING_OPTIMAL,
                                    VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mFallbackWhiteImg, mFallbackWhiteMem,
                                    VK_IMAGE_LAYOUT_UNDEFINED))
    {
        vkDestroyBuffer(mContext.Device(), staging, nullptr);
        vkFreeMemory(mContext.Device(), stagingMem, nullptr);
        toy::LogError("[VKRenderer] CreateFallbackWhiteTexture: CreateImage2D failed");
        return false;
    }

    VkCommandBuffer cmd = BeginOneTimeCommands();
    if (cmd == VK_NULL_HANDLE)
    {
        vkDestroyBuffer(mContext.Device(), staging, nullptr);
        vkFreeMemory(mContext.Device(), stagingMem, nullptr);
        DestroyFallbackWhiteTexture();
        return false;
    }

    toy::vkutil::CmdTransitionImageLayout(cmd, mFallbackWhiteImg, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                          VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_ACCESS_TRANSFER_WRITE_BIT);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {w, h, 1};

    vkCmdCopyBufferToImage(cmd, staging, mFallbackWhiteImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    toy::vkutil::CmdTransitionImageLayout(
        cmd, mFallbackWhiteImg, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);

    const bool uploaded = EndOneTimeCommands(cmd);

    vkDestroyBuffer(mContext.Device(), staging, nullptr);
    vkFreeMemory(mContext.Device(), stagingMem, nullptr);

    if (!uploaded)
    {
        return false;
    }

    mFallbackWhiteView =
        toy::vkutil::CreateImageView2D(mContext.Device(), mFallbackWhiteImg, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT);

    if (mFallbackWhiteView == VK_NULL_HANDLE)
    {
        toy::LogError("[VKRenderer] CreateFallbackWhiteTexture: CreateImageView2D failed");
        DestroyFallbackWhiteTexture();
        return false;
    }

    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sci.minLod = 0.0f;
    sci.maxLod = 0.0f;
    sci.maxAnisotropy = 1.0f;

    if (vkCreateSampler(mContext.Device(), &sci, nullptr, &mFallbackWhiteSampler) != VK_SUCCESS)
    {
        toy::LogError("[VKRenderer] CreateFallbackWhiteTexture: vkCreateSampler failed");
        DestroyFallbackWhiteTexture();
        return false;
    }

    return true;
}

void VKRenderer::DestroyFallbackWhiteTexture()
{
    if (!mContext.Device())
    {
        return;
    }

    if (mFallbackWhiteSampler != VK_NULL_HANDLE)
    {
        vkDestroySampler(mContext.Device(), mFallbackWhiteSampler, nullptr);
        mFallbackWhiteSampler = VK_NULL_HANDLE;
    }
    if (mFallbackWhiteView != VK_NULL_HANDLE)
    {
        vkDestroyImageView(mContext.Device(), mFallbackWhiteView, nullptr);
        mFallbackWhiteView = VK_NULL_HANDLE;
    }
    if (mFallbackWhiteImg != VK_NULL_HANDLE)
    {
        vkDestroyImage(mContext.Device(), mFallbackWhiteImg, nullptr);
        mFallbackWhiteImg = VK_NULL_HANDLE;
    }
    if (mFallbackWhiteMem != VK_NULL_HANDLE)
    {
        vkFreeMemory(mContext.Device(), mFallbackWhiteMem, nullptr);
        mFallbackWhiteMem = VK_NULL_HANDLE;
    }
}

} // namespace toy
