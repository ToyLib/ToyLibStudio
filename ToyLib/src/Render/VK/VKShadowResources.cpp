#include "Render/VK/VKShadowResources.h"
#include "Render/VK/VKShaderTypes.h"
#include "Render/VK/VKUtil.h"
#include "Utils/Log.h"

namespace toy
{
static VkFormat ChooseDepthFormat(VkPhysicalDevice phys)
{
    const VkFormat candidates[] = {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT};

    for (VkFormat f : candidates)
    {
        VkFormatProperties props{};
        vkGetPhysicalDeviceFormatProperties(phys, f, &props);
        if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
        {
            return f;
        }
    }
    return VK_FORMAT_UNDEFINED;
}

static bool HasStencil(VkFormat f)
{
    return (f == VK_FORMAT_D32_SFLOAT_S8_UINT) || (f == VK_FORMAT_D24_UNORM_S8_UINT);
}

static VkImageAspectFlags DepthAspect(VkFormat f)
{
    VkImageAspectFlags a = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (HasStencil(f))
    {
        a |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }
    return a;
}

//--------------------------------------------------------------
// Shadow resources
//--------------------------------------------------------------
bool VKShadowResources::Create(VkExtent2D extent, VkDescriptorPool pool, uint32_t frames,
                               VkDescriptorSetLayout scene, VkDescriptorSetLayout samples)
{
    Destroy();
    if (!mContext.Device() || !pool || !frames || !scene || !samples)
    {
        return false;
    }
    mDescPool = pool;
    if (!AllocateImages(extent.width, extent.height) ||
        !CreateShadowSceneUBOAndSet(scene, frames) || !CreateShadowSampleSet(samples, frames))
    {
        Destroy();
        return false;
    }
    UpdateShadowSampleSet();
    return true;
}

bool VKShadowResources::AllocateImages(uint32_t w, uint32_t h)
{
    mShadowExtent = {w, h};
    mShadowDepthFormat = ChooseDepthFormat(mContext.PhysicalDevice());
    if (mShadowDepthFormat == VK_FORMAT_UNDEFINED)
    {
        toy::LogError("[VKShadowResources] Shadow: no supported depth format.");
        return false;
    }

    //----------------------------------------------------------
    // Sampler (comparison)
    //----------------------------------------------------------
    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.anisotropyEnable = VK_FALSE;
    sci.maxAnisotropy = 1.0f;
    sci.compareEnable = VK_TRUE;
    sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sci.minLod = 0.0f;
    sci.maxLod = 0.0f;
    sci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    sci.unnormalizedCoordinates = VK_FALSE;

    if (vkCreateSampler(mContext.Device(), &sci, nullptr, &mShadowSampler) != VK_SUCCESS)
    {
        toy::LogError("[VKShadowResources] Shadow: vkCreateSampler failed.");
        return false;
    }

    //----------------------------------------------------------
    // Cascades (2 images)
    //----------------------------------------------------------
    mShadowCascades.resize(Count);

    for (int i = 0; i < Count; ++i)
    {
        ShadowCascade& c = mShadowCascades[i];

        if (!toy::vkutil::CreateImage2D(mContext.PhysicalDevice(), mContext.Device(), w, h, mShadowDepthFormat, VK_IMAGE_TILING_OPTIMAL,
                                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, c.depthImg, c.depthMem,
                                        VK_IMAGE_LAYOUT_UNDEFINED))
        {
            toy::LogError("[VKShadowResources] Shadow: CreateImage2D failed cascade=%d", i);
            return false;
        }

        c.depthView =
            toy::vkutil::CreateImageView2D(mContext.Device(), c.depthImg, mShadowDepthFormat, DepthAspect(mShadowDepthFormat));

        if (c.depthView == VK_NULL_HANDLE)
        {
            toy::LogError("[VKShadowResources] Shadow: CreateImageView2D failed cascade=%d", i);
            return false;
        }
    }
    return true;
}

void VKShadowResources::Destroy()
{
    if (!mDescPool)
    {
        return;
    }
    for (auto set : mShadowMapSet)
    {
        if (set)
        {
            vkFreeDescriptorSets(mContext.Device(), mDescPool, 1, &set);
        }
    }
    mShadowMapSet.clear();
    for (auto& uniform : mShadowUniform)
    {
        uniform.Destroy(mContext.Device(), mDescPool);
    }
    mDescPool = VK_NULL_HANDLE;
    for (const auto& c : mShadowCascades)
    {
        if (c.depthView)
        {
            vkDestroyImageView(mContext.Device(), c.depthView, nullptr);
        }
        if (c.depthImg)
        {
            vkDestroyImage(mContext.Device(), c.depthImg, nullptr);
        }
        if (c.depthMem)
        {
            vkFreeMemory(mContext.Device(), c.depthMem, nullptr);
        }
    }
    mShadowCascades.clear();

    if (mShadowSampler)
    {
        vkDestroySampler(mContext.Device(), mShadowSampler, nullptr);
        mShadowSampler = VK_NULL_HANDLE;
    }

    mShadowExtent = {0, 0};
    mShadowDepthFormat = VK_FORMAT_UNDEFINED;
}

bool VKShadowResources::CreateShadowSceneUBOAndSet(VkDescriptorSetLayout set0, uint32_t frameCount)
{
    for (int ci = 0; ci < Count; ++ci)
    {
        if (!mShadowUniform[ci].Create(mContext.Device(), mContext.PhysicalDevice(), mDescPool, set0, sizeof(VKShadowSceneUBO),
                                       frameCount))
        {
            toy::LogError("[VKShadowResources] Shadow: CreateShadowSceneUBOAndSet failed cascade=%d", ci);
            return false;
        }
    }

    return true;
}

bool VKShadowResources::CreateShadowSampleSet(VkDescriptorSetLayout set3, uint32_t frameCount)
{
    mShadowMapSet.assign(frameCount, VK_NULL_HANDLE);
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = mDescPool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &set3;
    for (auto& set : mShadowMapSet)
    {
        if (vkAllocateDescriptorSets(mContext.Device(), &ai, &set) != VK_SUCCESS)
        {
            return false;
        }
    }
    return true;
}

void VKShadowResources::UpdateShadowSampleSet()
{
    if (mContext.Device() == VK_NULL_HANDLE)
    {
        return;
    }
    if (mShadowMapSet.empty())
    {
        return;
    }
    if ((int)mShadowCascades.size() < Count)
    {
        return;
    }
    if (mShadowSampler == VK_NULL_HANDLE)
    {
        return;
    }

    // World の shader は VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL で読む前提
    const VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    for (size_t fi = 0; fi < mShadowMapSet.size(); ++fi)
    {
        VkDescriptorSet dst = mShadowMapSet[fi];
        if (dst == VK_NULL_HANDLE)
        {
            continue;
        }

        VkDescriptorImageInfo img0{};
        img0.imageView = mShadowCascades[0].depthView;
        img0.sampler = mShadowSampler;
        img0.imageLayout = layout;

        VkDescriptorImageInfo img1{};
        img1.imageView = mShadowCascades[1].depthView;
        img1.sampler = mShadowSampler;
        img1.imageLayout = layout;

        VkWriteDescriptorSet w[2]{};

        // set=3 binding=0 : cascade0
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[0].dstSet = dst;
        w[0].dstBinding = 0;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[0].descriptorCount = 1;
        w[0].pImageInfo = &img0;

        // set=3 binding=1 : cascade1
        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[1].dstSet = dst;
        w[1].dstBinding = 1;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[1].descriptorCount = 1;
        w[1].pImageInfo = &img1;

        vkUpdateDescriptorSets(mContext.Device(), 2, w, 0, nullptr);
    }
}

void VKShadowResources::Upload(int index, uint32_t frame, const VKShadowSceneUBO& ubo)
{
    mShadowUniform[index].Upload(mContext.Device(), frame, &ubo, sizeof(ubo));
}

void VKShadowResources::InitializeLayouts(VkCommandBuffer cmd)
{
    for (auto& c : mShadowCascades)
    {
        vkutil::CmdTransitionImageLayout(cmd, c.depthImg, DepthAspect(mShadowDepthFormat),
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_2_NONE, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0, VK_ACCESS_2_SHADER_READ_BIT);
        c.sampled = true;
    }
}

void VKShadowResources::BeginWrite(VkCommandBuffer cmd, int ci)
{
    auto& c = mShadowCascades[ci];
    if (!c.sampled)
    {
        return;
    }
    vkutil::CmdTransitionImageLayout(cmd, c.depthImg, DepthAspect(mShadowDepthFormat),
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        VK_ACCESS_2_SHADER_READ_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    c.sampled = false;
}

void VKShadowResources::FinishWrite(VkCommandBuffer cmd, int ci)
{
    auto& c = mShadowCascades[ci];
    if (c.sampled)
    {
        return;
    }
    vkutil::CmdTransitionImageLayout(cmd, c.depthImg, DepthAspect(mShadowDepthFormat),
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        VK_ACCESS_2_SHADER_READ_BIT);
    c.sampled = true;
}
} // namespace toy
