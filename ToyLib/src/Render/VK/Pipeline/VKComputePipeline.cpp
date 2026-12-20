#include "Utils/Log.h"
#include "Render/VK/Pipeline/VKComputePipeline.h"

#include "Render/VK/VKUtil.h"
#include "ShaderReflection.h"
#include "VKPipelineLayout.h"
#include <vector>

namespace toy
{

VKComputePipeline::~VKComputePipeline()
{
    Destroy();
}

//======================================================================
// Destroy
//======================================================================
void VKComputePipeline::Destroy()
{
    if (!mDevice)
    {
        return;
    }
    if (mPipeline)
    {
        vkDestroyPipeline(mDevice, mPipeline, nullptr);
    }
    mPipeline = VK_NULL_HANDLE;
    vkutil::DestroyPipelineLayout(mDevice, mLayout, mSetLayouts);
    mDevice = VK_NULL_HANDLE;
}

//======================================================================
// Bind
//======================================================================
void VKComputePipeline::Bind(VkCommandBuffer cmd) const
{
    // コマンドバッファとパイプラインの両方が有効な場合にだけバインドする。
    if (cmd == VK_NULL_HANDLE || mPipeline == VK_NULL_HANDLE)
    {
        return;
    }

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPipeline);
}

//======================================================================
bool VKComputePipeline::CreateStorage(VkDevice device, const std::string& path,
                                      uint32_t bindings, uint32_t bytes, uint32_t localSizeX)
{
    VKComputePipelineDesc desc;
    desc.csPath = path;
    desc.localSizeX = localSizeX;
    desc.pushDescriptorSet = 0;
    VKDescriptorSetLayoutDesc layout;
    for (uint32_t i = 0; i < bindings; ++i)
    {
        layout.bindings.push_back({i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT});
    }
    desc.setLayouts.push_back(layout);
    desc.pushConstants.push_back({VK_SHADER_STAGE_COMPUTE_BIT, 0, bytes});
    return Create(device, desc);
}

bool VKComputePipeline::Create(VkDevice device, const VKComputePipelineDesc& desc)
{
    Destroy();

    if (device == VK_NULL_HANDLE)
    {
        toy::LogError("[VKComputePipeline] Create failed: device is null");
        return false;
    }

    if (desc.csPath.empty())
    {
        toy::LogError("[VKComputePipeline] Create failed: csPath is empty");
        return false;
    }

    std::vector<uint8_t> csBytes;
    if (!vkutil::ReadFileBinary(desc.csPath, csBytes))
    {
        toy::LogError("Cannot read shader %s", desc.csPath.c_str());
        return false;
    }
#if TOY_REFLECT_ENABLED
    if (!reflection::Check(desc.csPath, csBytes, VK_SHADER_STAGE_COMPUTE_BIT,
                           desc.setLayouts, desc.pushConstants, desc.localSizeX))
    {
        return false;
    }
#endif
    mDevice = device;

    //----------------------------------------------------------
    // Compute shader module
    //----------------------------------------------------------
    VkShaderModule cs = vkutil::CreateShaderModule(device, csBytes);
    if (cs == VK_NULL_HANDLE)
    {
        toy::LogError("[VKComputePipeline] CreateShaderModule failed: %s", desc.csPath.c_str());
        return false;
    }

    if (!vkutil::CreatePipelineLayout(device, desc.setLayouts, desc.pushDescriptorSet,
                                      desc.pushConstants, mLayout, mSetLayouts))
    {
        vkDestroyShaderModule(device, cs, nullptr);
        Destroy();
        return false;
    }

    //----------------------------------------------------------
    // Compute stage
    //----------------------------------------------------------
    VkPipelineShaderStageCreateInfo stage{};
    stage.sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage  = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = cs;
    stage.pName  = "main";

    //----------------------------------------------------------
    // Compute pipeline
    //----------------------------------------------------------
    VkComputePipelineCreateInfo ci{};
    ci.sType  = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    ci.stage  = stage;
    ci.layout = mLayout;

    VkResult vr = vkCreateComputePipelines(
        device,
        VK_NULL_HANDLE,
        1,
        &ci,
        nullptr,
        &mPipeline);

    vkDestroyShaderModule(device, cs, nullptr);

    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKComputePipeline] vkCreateComputePipelines failed: %d", static_cast<int>(vr));
        Destroy();
        return false;
    }

    return true;
}

} // namespace toy
