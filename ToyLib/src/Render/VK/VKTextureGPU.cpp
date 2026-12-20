#include "Asset/Material/Texture.h"
#include "Render/VK/VKUtil.h"
#include "Render/VK/VKUploadQueue.h"
// Render/VK/VKTextureGPU.cpp
#include "Utils/Log.h"
#include "Render/VK/VKTextureGPU.h"
#include "Render/RenderBackendState.h"
#include "Render/VK/VKDeviceRetirement.h"

#include <cstring>
#include <vector>

namespace toy {

bool Texture::WrapVKRenderTarget(void* device,
                                 void* image,
                                 void* view,
                                 void* sampler,
                                 int width,
                                 int height)
{
    Unload();

    auto gpu = std::make_unique<VKTextureGPU>();
    if (!gpu->WrapExternalRenderTarget(
            (VkDevice)device,
            (VkImage)image,
            (VkImageView)view,
            (VkSampler)sampler,
            width,
            height))
    {
        return false;
    }

    mWidth  = width;
    mHeight = height;
    mGPU = std::move(gpu);
    return true;
}


static VkPhysicalDevice GetVKPhysicalDevice()
{
    return (VkPhysicalDevice)RenderBackendState::Get().GetVKPhysicalDevice();
}

static VkDevice GetVKDevice()
{
    return (VkDevice)RenderBackendState::Get().GetVKDevice();
}

static VkQueue GetVKGraphicsQueue()
{
    return (VkQueue)RenderBackendState::Get().GetVKGraphicsQueue();
}

static VkCommandPool GetVKCommandPool()
{
    return (VkCommandPool)RenderBackendState::Get().GetVKCommandPool();
}

VKTextureGPU::VKTextureGPU()
{
    mUploads = RenderBackendState::Get().GetVKUploads();
    mRetirement = RenderBackendState::Get().GetVKRetirement();
    mPhysicalDevice = GetVKPhysicalDevice();
    mDevice         = GetVKDevice();
    mGraphicsQueue  = GetVKGraphicsQueue();
    mCommandPool    = GetVKCommandPool();
}

VKTextureGPU::~VKTextureGPU()
{
    Unload();
}

void VKTextureGPU::Unload()
{
    if (!mDevice)
    {
        return;
    }

    if (mTicket)
    {
        if (auto uploads = mUploads.lock())
        {
            uploads->Cancel(mTicket);
        }
        mTicket = 0;
    }
    if (mOwnsImage)
    {
        if (auto owner = mRetirement.lock())
        {
            owner->RetireImage(mSampler, mView, mImage, mMemory);
        }
    }
    mSampler = VK_NULL_HANDLE;
    mView = VK_NULL_HANDLE;
    mImage = VK_NULL_HANDLE;
    mMemory = VK_NULL_HANDLE;

    mWidth = 0;
    mHeight = 0;
    mOwnsImage = true;
}

void VKTextureGPU::SetActive(int /*unit*/)
{
    // 画像とサンプラーはディスクリプタ経由でバインドするため、ここでの操作は不要。
}

bool VKTextureGPU::CreateFromPixels(const void* pixels, int width, int height, bool hasAlpha)
{
    if (mRetirement.expired() || !mDevice || !mPhysicalDevice || !mGraphicsQueue || !mCommandPool)
    {
        toy::LogError("[VKTextureGPU] context is not set.");
        return false;
    }
    if (!pixels || width <= 0 || height <= 0)
    {
        return false;
    }

    Unload();

    mWidth = width;
    mHeight = height;

    // 内部は常にRGBA8
    const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;

    if (!CreateImage(width, height, format,
                     VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
    {
        Unload();
        return false;
    }

    // 入力をRGBA8に正規化してからアップロード
    std::vector<uint8_t> rgba;
    const uint8_t* src = reinterpret_cast<const uint8_t*>(pixels);

    if (!hasAlpha)
    {
        // 入力がRGB8(3byte/pixel)前提 → RGBA8へ展開（A=255）
        rgba.resize((size_t)width * (size_t)height * 4);

        const size_t n = (size_t)width * (size_t)height;
        for (size_t i = 0; i < n; ++i)
        {
            rgba[i * 4 + 0] = src[i * 3 + 0];
            rgba[i * 4 + 1] = src[i * 3 + 1];
            rgba[i * 4 + 2] = src[i * 3 + 2];
            rgba[i * 4 + 3] = 255;
        }
    }

    // Queue only fully constructed destinations. Both paths copy the input
    // before returning, including pixels owned by a temporary SDL surface.
    if (!CreateImageView(format) || !CreateSampler() ||
        !UploadRGBA8(hasAlpha ? pixels : rgba.data(), width, height))
    {
        Unload();
        return false;
    }

    return true;
}

void VKTextureGPU::CreateShadowMap(int /*width*/, int /*height*/)
{
    // 影生成用の深度画像はレンダラー側で管理する。
}

void VKTextureGPU::CreateRenderColorRGBA8(int /*w*/, int /*h*/)
{
    // オフスクリーン描画用の画像はレンダーターゲット側で確保する。
}

//--------------------------------------------------------------
// helpers
//--------------------------------------------------------------
uint32_t VKTextureGPU::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const
{
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(mPhysicalDevice, &mp);

    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
    {
        const bool typeOk = (typeBits & (1u << i)) != 0;
        const bool propOk = (mp.memoryTypes[i].propertyFlags & props) == props;
        if (typeOk && propOk)
        {
            return i;
        }
    }
    return UINT32_MAX;
}

bool VKTextureGPU::CreateBuffer(VkDeviceSize size,
                                VkBufferUsageFlags usage,
                                VkMemoryPropertyFlags memFlags,
                                VkBuffer& outBuf,
                                VkDeviceMemory& outMem)
{
    outBuf = VK_NULL_HANDLE;
    outMem = VK_NULL_HANDLE;

    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size  = size;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(mDevice, &bci, nullptr, &outBuf) != VK_SUCCESS)
    {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(mDevice, outBuf, &req);

    const uint32_t memType = FindMemoryType(req.memoryTypeBits, memFlags);
    if (memType == UINT32_MAX)
    {
        vkDestroyBuffer(mDevice, outBuf, nullptr);
        outBuf = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = req.size;
    mai.memoryTypeIndex = memType;

    if (vkAllocateMemory(mDevice, &mai, nullptr, &outMem) != VK_SUCCESS)
    {
        vkDestroyBuffer(mDevice, outBuf, nullptr);
        outBuf = VK_NULL_HANDLE;
        return false;
    }

    if (vkBindBufferMemory(mDevice, outBuf, outMem, 0) != VK_SUCCESS)
    {
        VKRetiredBuffer{outBuf, outMem}.Destroy(mDevice);
        outBuf = VK_NULL_HANDLE;
        outMem = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool VKTextureGPU::CreateImage(int width, int height, VkFormat format,
                               VkImageUsageFlags usage, VkMemoryPropertyFlags memFlags)
{
    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.extent.width  = (uint32_t)width;
    ici.extent.height = (uint32_t)height;
    ici.extent.depth  = 1;
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.format = format;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ici.usage = usage;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateImage(mDevice, &ici, nullptr, &mImage) != VK_SUCCESS)
    {
        mImage = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(mDevice, mImage, &req);

    const uint32_t memType = FindMemoryType(req.memoryTypeBits, memFlags);
    if (memType == UINT32_MAX)
    {
        vkDestroyImage(mDevice, mImage, nullptr);
        mImage = VK_NULL_HANDLE;
        return false;
    }

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = req.size;
    mai.memoryTypeIndex = memType;

    if (vkAllocateMemory(mDevice, &mai, nullptr, &mMemory) != VK_SUCCESS)
    {
        vkDestroyImage(mDevice, mImage, nullptr);
        mImage = VK_NULL_HANDLE;
        mMemory = VK_NULL_HANDLE;
        return false;
    }

    return vkBindImageMemory(mDevice, mImage, mMemory, 0) == VK_SUCCESS;
}

bool VKTextureGPU::CreateImageView(VkFormat format)
{
    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = mImage;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = format;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.baseMipLevel = 0;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.baseArrayLayer = 0;
    ivci.subresourceRange.layerCount = 1;

    if (vkCreateImageView(mDevice, &ivci, nullptr, &mView) != VK_SUCCESS)
    {
        mView = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool VKTextureGPU::CreateSampler()
{
    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.maxAnisotropy = 1.0f;
    sci.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    sci.unnormalizedCoordinates = VK_FALSE;
    sci.compareEnable = VK_FALSE;
    sci.compareOp = VK_COMPARE_OP_ALWAYS;
    sci.minLod = 0.0f;
    sci.maxLod = 0.0f;

    if (vkCreateSampler(mDevice, &sci, nullptr, &mSampler) != VK_SUCCESS)
    {
        mSampler = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

bool VKTextureGPU::UploadRGBA8(const void* pixels, int width, int height)
{
    if (auto uploads = mUploads.lock())
    {
        mTicket = uploads->Image(pixels, mImage, width, height);
        if (mTicket)
        {
            return true;
        }
    }
    const VkDeviceSize size = (VkDeviceSize)width * (VkDeviceSize)height * 4;

    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;

    if (!CreateBuffer(size,
                      VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                      VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                      staging,
                      stagingMem))
    {
        return false;
    }

    void* mapped = nullptr;
    if (vkMapMemory(mDevice, stagingMem, 0, size, 0, &mapped) != VK_SUCCESS)
    {
        vkDestroyBuffer(mDevice, staging, nullptr);
        vkFreeMemory(mDevice, stagingMem, nullptr);
        return false;
    }
    std::memcpy(mapped, pixels, (size_t)size);
    vkUnmapMemory(mDevice, stagingMem);

    const auto cmd = vkutil::BeginOneTime(mDevice, mCommandPool);
    if (!cmd)
    {
        vkDestroyBuffer(mDevice, staging, nullptr);
        vkFreeMemory(mDevice, stagingMem, nullptr);
        return false;
    }

    VKUploadQueue::CopyImage(cmd, staging, 0, mImage, width, height);

    const auto result = vkutil::FinishOneTime(mDevice, mCommandPool, mGraphicsQueue, cmd);

    vkDestroyBuffer(mDevice, staging, nullptr);
    vkFreeMemory(mDevice, stagingMem, nullptr);

    return result == VK_SUCCESS;
}

bool VKTextureGPU::WrapExternalRenderTarget(VkDevice device,
                                            VkImage image,
                                            VkImageView view,
                                            VkSampler sampler,
                                            int width,
                                            int height)
{
    Unload();

    if (device == VK_NULL_HANDLE ||
        image == VK_NULL_HANDLE ||
        view == VK_NULL_HANDLE ||
        sampler == VK_NULL_HANDLE ||
        width <= 0 || height <= 0)
    {
        return false;
    }

    mDevice    = device;
    mImage     = image;
    mView      = view;
    mSampler   = sampler;
    mWidth     = width;
    mHeight    = height;
    mOwnsImage = false;

    return true;
}

} // namespace toy
