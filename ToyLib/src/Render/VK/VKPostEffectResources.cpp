#include "Render/VK/VKPostEffectResources.h"
#include "Render/VK/Pipeline/VKPipelineLibrary.h"
#include "Render/VK/Pipeline/VKPipelinePresets.h"
#include "Render/VK/VKPostMidTarget.h"
#include "Render/VK/VKSceneRenderTarget.h"

namespace toy
{
VKPostEffectResources::VKPostEffectResources() = default;
VKPostEffectResources::~VKPostEffectResources() = default;

void VKPostEffectResources::Destroy()
{
    mMid.reset();
    mScene.reset();
}

bool VKPostEffectResources::Prepare(VkDevice device, VkExtent2D extent, VkFormat color, bool twoStages,
                                    VKPipelineLibrary& pipelines, const std::string& shaderPath)
{
    auto* post = pipelines.Get("PostEffect");
    if (!device || !extent.width || !extent.height || !post || !post->IsValid())
    {
        return false;
    }
    if (!mScene || mScene->GetColorFormat() != color)
    {
        mScene = std::make_unique<VKSceneRenderTarget>(color);
    }
    if (!mScene->Resize(extent.width, extent.height))
    {
        mScene.reset();
        return false;
    }
    if (!twoStages)
    {
        return true;
    }

    // The intermediate target has its own fixed color format and no depth attachment.
    if (!mMid)
    {
        mMid = std::make_unique<VKPostMidTarget>();
    }
    if (!mMid->Resize(extent.width, extent.height))
    {
        mMid.reset();
        return false;
    }
    auto* mid = pipelines.Get("PostEffectMid");
    if (mid && mid->IsValid())
    {
        return true;
    }
    const auto desc = VKPipelinePresets::MakePostEffect(shaderPath + "VK/spv/");
    return pipelines.CreatePipeline("PostEffectMid", device,
                                    {mMid->GetColorFormat(), VK_FORMAT_UNDEFINED}, extent, desc);
}
} // namespace toy
