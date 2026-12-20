//======================================================================
// VKPostMidTarget.cpp
//======================================================================
#include "Utils/Log.h"
#include "Render/VK/VKPostMidTarget.h"

#include "Render/RenderBackendState.h"
#include "Render/VK/VKDeviceRetirement.h"
#include "Render/VK/VKUtil.h"
#include "Asset/Material/Texture.h"


namespace toy {

VKPostMidTarget::~VKPostMidTarget()
{
    Unload();
}

//------------------------------------------------------------------------------
// Bind/Unbind (VK: no-op)
//------------------------------------------------------------------------------
void VKPostMidTarget::Bind()
{
    // 描画開始の処理は VKRenderer::DrawPostEffectPass 側で行う。
}

void VKPostMidTarget::Unbind()
{
    // no-op
}

//------------------------------------------------------------------------------
// Resize
//------------------------------------------------------------------------------
bool VKPostMidTarget::Resize(int w, int h)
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
VkExtent2D VKPostMidTarget::GetExtent() const
{
    VkExtent2D e{};
    e.width  = (mW > 0) ? static_cast<uint32_t>(mW) : 0;
    e.height = (mH > 0) ? static_cast<uint32_t>(mH) : 0;
    return e;
}

//------------------------------------------------------------------------------
// Create
//------------------------------------------------------------------------------
bool VKPostMidTarget::Create(int w, int h)
{
    if (w <= 0 || h <= 0)
    {
        toy::LogError("[VKPostMidTarget] Create failed: invalid size %dx%d", w, h);
        return false;
    }

    auto& backend = RenderBackendState::Get();
    auto owner = backend.GetVKRetirement().lock();
    if (!owner)
    {
        return false;
    }
    if (owner != mRetirement.lock())
    {
        Unload();
    }
    mRetirement = owner;
    mPhysicalDevice = static_cast<VkPhysicalDevice>(backend.GetVKPhysicalDevice());
    mDevice         = static_cast<VkDevice>(backend.GetVKDevice());

    if (mPhysicalDevice == VK_NULL_HANDLE || mDevice == VK_NULL_HANDLE)
    {
        toy::LogError("[VKPostMidTarget] Create failed: device/physical is null.");
        return false;
    }

    // サイズ依存分だけ作り直す(Samplerは使い回す)
    DestroySizedResources();

    mW = w;
    mH = h;

    if (!CreateImage())
    {
        toy::LogError("[VKPostMidTarget] CreateImage failed.");
        Unload();
        return false;
    }

    // colorをfinalLayout(SHADER_READ_ONLY_OPTIMAL)へ先に遷移しておく。
    //   VKSceneRenderTargetと同じ理由(初回フレームでUNDEFINEDのままサンプルされるのを防ぐ)。
    if (!vkutil::PrepareSampledImage(mDevice, static_cast<VkCommandPool>(backend.GetVKCommandPool()),
                                     static_cast<VkQueue>(backend.GetVKGraphicsQueue()), mColorImage))
    {
        Unload();
        return false;
    }

    if (!CreateColorSampler())
    {
        toy::LogError("[VKPostMidTarget] CreateColorSampler failed.");
        Unload();
        return false;
    }

    if (!CreateWrappedColorTexture())
    {
        toy::LogError("[VKPostMidTarget] CreateWrappedColorTexture failed.");
        Unload();
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// Unload
//------------------------------------------------------------------------------
void VKPostMidTarget::Unload()
{
    DestroySizedResources();
    if (auto owner = mRetirement.lock())
    {
        owner->RetireImage(mColorSampler, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE);
    }
    mColorSampler = VK_NULL_HANDLE;
    mW = mH = 0;
}

// Keep the sampler across same-device resizes.
void VKPostMidTarget::DestroySizedResources()
{
    if (mColorTex)
    {
        mColorTex->Unload();
    }
    mColorTex.reset();
    if (auto owner = mRetirement.lock())
    {
        owner->RetireImage(VK_NULL_HANDLE, mColorView, mColorImage, mColorMem);
    }
    mColorView = VK_NULL_HANDLE;
    mColorImage = VK_NULL_HANDLE;
    mColorMem = VK_NULL_HANDLE;
}

//------------------------------------------------------------------------------
// CreateImage
//------------------------------------------------------------------------------
bool VKPostMidTarget::CreateImage()
{
    const VkImageUsageFlags usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT;

    VkImageCreateInfo ici{};
    ici.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType     = VK_IMAGE_TYPE_2D;
    ici.format        = mColorFormat;
    ici.extent.width  = static_cast<uint32_t>(mW);
    ici.extent.height = static_cast<uint32_t>(mH);
    ici.extent.depth  = 1;
    ici.mipLevels     = 1;
    ici.arrayLayers   = 1;
    ici.samples       = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
    ici.usage         = usage;
    ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult vr = vkCreateImage(mDevice, &ici, nullptr, &mColorImage);
    if (vr != VK_SUCCESS || mColorImage == VK_NULL_HANDLE)
    {
        mColorImage = VK_NULL_HANDLE;
        toy::LogError("[VKPostMidTarget] vkCreateImage failed: %d", static_cast<int>(vr));
        return false;
    }

    VkMemoryRequirements memReq{};
    vkGetImageMemoryRequirements(mDevice, mColorImage, &memReq);

    VkMemoryAllocateInfo mai{};
    mai.sType           = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize  = memReq.size;
    mai.memoryTypeIndex = FindMemoryType(memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (mai.memoryTypeIndex == UINT32_MAX)
    {
        toy::LogError("[VKPostMidTarget] FindMemoryType failed.");
        return false;
    }

    vr = vkAllocateMemory(mDevice, &mai, nullptr, &mColorMem);
    if (vr != VK_SUCCESS || mColorMem == VK_NULL_HANDLE)
    {
        mColorMem = VK_NULL_HANDLE;
        toy::LogError("[VKPostMidTarget] vkAllocateMemory failed: %d", static_cast<int>(vr));
        return false;
    }

    vr = vkBindImageMemory(mDevice, mColorImage, mColorMem, 0);
    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKPostMidTarget] vkBindImageMemory failed: %d", static_cast<int>(vr));
        return false;
    }

    VkImageViewCreateInfo ivci{};
    ivci.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image    = mColorImage;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format   = mColorFormat;

    ivci.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.baseMipLevel   = 0;
    ivci.subresourceRange.levelCount     = 1;
    ivci.subresourceRange.baseArrayLayer = 0;
    ivci.subresourceRange.layerCount     = 1;

    vr = vkCreateImageView(mDevice, &ivci, nullptr, &mColorView);
    if (vr != VK_SUCCESS || mColorView == VK_NULL_HANDLE)
    {
        mColorView = VK_NULL_HANDLE;
        toy::LogError("[VKPostMidTarget] vkCreateImageView failed: %d", static_cast<int>(vr));
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// CreateColorSampler
//  - サイズ非依存なので一度作ったら使い回す
//------------------------------------------------------------------------------
bool VKPostMidTarget::CreateColorSampler()
{
    if (mColorSampler != VK_NULL_HANDLE)
    {
        return true;
    }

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
        toy::LogError("[VKPostMidTarget] vkCreateSampler failed: %d", static_cast<int>(vr));
        return false;
    }

    return true;
}

//------------------------------------------------------------------------------
// CreateWrappedColorTexture
//------------------------------------------------------------------------------
bool VKPostMidTarget::CreateWrappedColorTexture()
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
// FindMemoryType
//------------------------------------------------------------------------------
uint32_t VKPostMidTarget::FindMemoryType(uint32_t typeBits, VkMemoryPropertyFlags props) const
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
