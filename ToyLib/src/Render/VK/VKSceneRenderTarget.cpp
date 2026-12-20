//======================================================================
// VKSceneRenderTarget.cpp
//======================================================================
#include "Utils/Log.h"
#include "Render/VK/VKSceneRenderTarget.h"

#include "Render/RenderBackendState.h"
#include "Render/VK/VKDeviceRetirement.h"
#include "Render/VK/VKUtil.h"
#include "Asset/Material/Texture.h"

#include <vector>
#include <algorithm>

namespace toy {

VKSceneRenderTarget::~VKSceneRenderTarget()
{
    Unload();
}

//------------------------------------------------------------------------------
// Bind/Unbind (VK: no-op)
//------------------------------------------------------------------------------
void VKSceneRenderTarget::Bind()
{
    // Vulkanは “現在のcmd” が必要になるので、
    // IRenderTargetのBind/Unbindだけでは開始できない。
    // 描画開始の処理は VKRenderer::DrawToRenderTarget 側で行う。
}

void VKSceneRenderTarget::Unbind()
{
    // no-op
}

//------------------------------------------------------------------------------
// Resize
//------------------------------------------------------------------------------
bool VKSceneRenderTarget::Resize(int w, int h)
{
    if (w == mW && h == mH)
    {
        return true;
    }
    return Create(w, h);
}

//------------------------------------------------------------------------------
// GetExtent
//------------------------------------------------------------------------------
VkExtent2D VKSceneRenderTarget::GetExtent() const
{
    VkExtent2D e{};
    e.width  = (mW > 0) ? static_cast<uint32_t>(mW) : 0;
    e.height = (mH > 0) ? static_cast<uint32_t>(mH) : 0;
    return e;
}

//------------------------------------------------------------------------------
// Create
//------------------------------------------------------------------------------
bool VKSceneRenderTarget::Create(int w, int h)
{
    if (w <= 0 || h <= 0)
    {
        toy::LogError("[VKSceneRenderTarget] Create failed: invalid size %dx%d", w, h);
        return false;
    }

    // backend handles
    auto& backend = RenderBackendState::Get();
    auto owner = backend.GetVKRetirement().lock();
    if (!owner)
    {
        return false;
    }
    Unload();
    mRetirement = owner;
    mPhysicalDevice = static_cast<VkPhysicalDevice>(backend.GetVKPhysicalDevice());
    mDevice         = static_cast<VkDevice>(backend.GetVKDevice());

    if (mPhysicalDevice == VK_NULL_HANDLE || mDevice == VK_NULL_HANDLE)
    {
        toy::LogError("[VKSceneRenderTarget] Create failed: device/physical is null.");
        return false;
    }

    mW = w;
    mH = h;

    mDepthFormat = vkutil::ChooseDepthFormat(mPhysicalDevice);
    if (mDepthFormat == VK_FORMAT_UNDEFINED)
    {
        toy::LogError("[VKSceneRenderTarget] ChooseDepthFormat failed.");
        Unload();
        return false;
    }

    if (!CreateImages())
    {
        toy::LogError("[VKSceneRenderTarget] CreateImages failed.");
        Unload();
        return false;
    }

    // colorをfinalLayout(SHADER_READ_ONLY_OPTIMAL)へ先に遷移しておく。
    //   これをしないと、まだ一度もこのRTへ描画していない最初のフレームで
    //   PostEffectパスが先にサンプルしてしまった場合、UNDEFINEDレイアウトの
    //   まま読むことになりVUID違反(内容もゴミ)になる
    //   (Validation Layerで実際に検出)。中身が初回だけゴミなのは変わらないが、
    //   少なくとも仕様違反にはならない。
    if (!vkutil::PrepareSampledImage(mDevice, static_cast<VkCommandPool>(backend.GetVKCommandPool()),
                                     static_cast<VkQueue>(backend.GetVKGraphicsQueue()), mColorImage))
    {
        Unload();
        return false;
    }

    if (!CreateColorSampler())
    {
        toy::LogError("[VKSceneRenderTarget] CreateColorSampler failed.");
        Unload();
        return false;
    }

    if (!CreateWrappedColorTexture())
    {
        toy::LogError("[VKSceneRenderTarget] CreateWrappedColorTexture failed.");
        Unload();
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// Unload
//------------------------------------------------------------------------------
void VKSceneRenderTarget::Unload()
{
    // Invalidate borrowed wrappers too, even if a sprite retains a shared_ptr.
    if (mColorTex)
    {
        mColorTex->Unload();
    }
    mColorTex.reset();
    if (auto owner = mRetirement.lock())
    {
        owner->RetireImage(mColorSampler, mColorView, mColorImage, mColorMem);
        owner->RetireImage(VK_NULL_HANDLE, mDepthView, mDepthImage, mDepthMem);
    }
    mColorSampler = VK_NULL_HANDLE;
    mColorView = mDepthView = VK_NULL_HANDLE;
    mColorImage = mDepthImage = VK_NULL_HANDLE;
    mColorMem = mDepthMem = VK_NULL_HANDLE;
    mW = mH = 0;
}

//------------------------------------------------------------------------------
// CreateImages
//------------------------------------------------------------------------------
bool VKSceneRenderTarget::CreateImages()
{
    const VkImageUsageFlags colorUsage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT |
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    if (!CreateImage2D(
            mW, mH,
            mColorFormat,
            colorUsage,
            VK_IMAGE_ASPECT_COLOR_BIT,
            mColorImage,
            mColorMem,
            mColorView))
    {
        return false;
    }

    const VkImageUsageFlags depthUsage =
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;

    VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (mDepthFormat == VK_FORMAT_D24_UNORM_S8_UINT ||
        mDepthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT)
    {
        depthAspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    if (!CreateImage2D(
            mW, mH,
            mDepthFormat,
            depthUsage,
            depthAspect,
            mDepthImage,
            mDepthMem,
            mDepthView))
    {
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// CreateColorSampler
//------------------------------------------------------------------------------
bool VKSceneRenderTarget::CreateColorSampler()
{
    VkSamplerCreateInfo ci{};
    ci.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    ci.magFilter    = VK_FILTER_LINEAR;
    ci.minFilter    = VK_FILTER_LINEAR;
    ci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    ci.mipmapMode   = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    ci.minLod       = 0.0f;
    ci.maxLod       = 1.0f;
    ci.mipLodBias   = 0.0f;
    ci.anisotropyEnable = VK_FALSE;
    ci.maxAnisotropy    = 1.0f;
    ci.compareEnable    = VK_FALSE;
    ci.compareOp        = VK_COMPARE_OP_ALWAYS;
    ci.borderColor      = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    ci.unnormalizedCoordinates = VK_FALSE;

    const VkResult vr = vkCreateSampler(mDevice, &ci, nullptr, &mColorSampler);
    if (vr != VK_SUCCESS || mColorSampler == VK_NULL_HANDLE)
    {
        mColorSampler = VK_NULL_HANDLE;
        toy::LogError("[VKSceneRenderTarget] vkCreateSampler failed: %d", static_cast<int>(vr));
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// CreateWrappedColorTexture
//------------------------------------------------------------------------------
bool VKSceneRenderTarget::CreateWrappedColorTexture()
{
    mColorTex = std::make_shared<Texture>();
    if (!mColorTex)
    {
        return false;
    }

    if (!mColorTex->WrapVKRenderTarget(
            (void*)mDevice,
            (void*)mColorImage,
            (void*)mColorView,
            (void*)mColorSampler,
            mW,
            mH))
    {
        mColorTex.reset();
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// CreateImage2D
//------------------------------------------------------------------------------
bool VKSceneRenderTarget::CreateImage2D(
    int w,
    int h,
    VkFormat format,
    VkImageUsageFlags usage,
    VkImageAspectFlags aspect,
    VkImage& outImage,
    VkDeviceMemory& outMem,
    VkImageView& outView)
{
    VkImageCreateInfo ici{};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = format;
    ici.extent.width  = static_cast<uint32_t>(w);
    ici.extent.height = static_cast<uint32_t>(h);
    ici.extent.depth  = 1;
    ici.mipLevels     = 1;
    ici.arrayLayers   = 1;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = usage;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult vr = vkCreateImage(mDevice, &ici, nullptr, &outImage);
    if (vr != VK_SUCCESS || outImage == VK_NULL_HANDLE)
    {
        outImage = VK_NULL_HANDLE;
        toy::LogError("[VKSceneRenderTarget] vkCreateImage failed: %d", static_cast<int>(vr));
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(mDevice, outImage, &memReq);

    VkMemoryAllocateInfo mai{};
    mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = memReq.size;
    mai.memoryTypeIndex = FindMemoryType(memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (mai.memoryTypeIndex == UINT32_MAX)
    {
        toy::LogError("[VKSceneRenderTarget] FindMemoryType failed.");
        return false;
    }

    vr = vkAllocateMemory(mDevice, &mai, nullptr, &outMem);
    if (vr != VK_SUCCESS || outMem == VK_NULL_HANDLE)
    {
        outMem = VK_NULL_HANDLE;
        toy::LogError("[VKSceneRenderTarget] vkAllocateMemory failed: %d", static_cast<int>(vr));
        return false;
    }

    vr = vkBindImageMemory(mDevice, outImage, outMem, 0);
    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKSceneRenderTarget] vkBindImageMemory failed: %d", static_cast<int>(vr));
        return false;
    }

    VkImageViewCreateInfo ivci{};
    ivci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image    = outImage;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format   = format;

    ivci.subresourceRange.aspectMask     = aspect;
    ivci.subresourceRange.baseMipLevel   = 0;
    ivci.subresourceRange.levelCount     = 1;
    ivci.subresourceRange.baseArrayLayer = 0;
    ivci.subresourceRange.layerCount     = 1;

    vr = vkCreateImageView(mDevice, &ivci, nullptr, &outView);
    if (vr != VK_SUCCESS || outView == VK_NULL_HANDLE)
    {
        outView = VK_NULL_HANDLE;
        toy::LogError("[VKSceneRenderTarget] vkCreateImageView failed: %d", static_cast<int>(vr));
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// FindMemoryType
//------------------------------------------------------------------------------
uint32_t VKSceneRenderTarget::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const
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


} // namespace toy
