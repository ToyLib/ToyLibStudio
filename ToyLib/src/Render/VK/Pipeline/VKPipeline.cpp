#include "Utils/Log.h"
#include "Render/VK/Pipeline/VKPipeline.h"
#include "ShaderReflection.h"
#include "VKPipelineLayout.h"
#include "Render/VK/VKUtil.h" // ReadFileBinary / CreateShaderModule
#include <vector>

namespace toy
{

VKPipeline::~VKPipeline()
{
    Destroy();
}

void VKPipeline::Destroy()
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

void VKPipeline::BuildVertexInput(
    VKPipelineDesc::VertexLayout layout,
    std::vector<VkVertexInputBindingDescription>& outBindings,
    std::vector<VkVertexInputAttributeDescription>& outAttrs)
{
    outBindings.clear();
    outAttrs.clear();

    auto addBinding = [&](uint32_t binding, uint32_t stride, VkVertexInputRate rate)
    {
        VkVertexInputBindingDescription b{};
        b.binding   = binding;
        b.stride    = stride;
        b.inputRate = rate;
        outBindings.push_back(b);
    };

    auto addAttr = [&](uint32_t loc, uint32_t binding, VkFormat fmt, uint32_t offset)
    {
        VkVertexInputAttributeDescription a{};
        a.location = loc;
        a.binding  = binding;
        a.format   = fmt;
        a.offset   = offset;
        outAttrs.push_back(a);
    };

    using Layout = VKPipelineDesc::VertexLayout;
    switch (layout)
    {
        case Layout::Sprite_Pos3Nrm3Uv2:
        case Layout::Mesh_Pos3Nrm3Uv2:
        case Layout::Mesh_Pos3:
        case Layout::Mesh_Pos3Uv2:
        case Layout::Skinned_Pos3Nrm3Uv2_Bone4U32_Weight4:
        case Layout::Skinned_Pos3_Bone4U32_Weight4:
        {
            const bool skinned = layout == Layout::Skinned_Pos3Nrm3Uv2_Bone4U32_Weight4 ||
                                 layout == Layout::Skinned_Pos3_Bone4U32_Weight4;
            const bool positionOnly = layout == Layout::Mesh_Pos3 ||
                                      layout == Layout::Skinned_Pos3_Bone4U32_Weight4;
            addBinding(0, skinned ? 64 : 32, VK_VERTEX_INPUT_RATE_VERTEX);
            addAttr(0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0);
            if (!positionOnly)
            {
                if (layout != Layout::Mesh_Pos3Uv2)
                {
                    addAttr(1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12);
                }
                addAttr(2, 0, VK_FORMAT_R32G32_SFLOAT, 24);
            }
            if (skinned)
            {
                addAttr(3, 0, VK_FORMAT_R32G32B32A32_UINT, 32);
                addAttr(4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 48);
            }
            break;
        }

        case Layout::Vec2_Pos2:
        {
            // binding 0 : pos2
            addBinding(0, 8, VK_VERTEX_INPUT_RATE_VERTEX);

            addAttr(0, 0, VK_FORMAT_R32G32_SFLOAT, 0);
            break;
        }
            
        case Layout::PointCloud:
            addBinding(0, 32, VK_VERTEX_INPUT_RATE_INSTANCE);
            addAttr(0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0);
            addAttr(1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16);
            break;

        case Layout::Particle_Pos3Uv2_InstPos3Life1:
        {
            addBinding(0, 32, VK_VERTEX_INPUT_RATE_VERTEX);
            addAttr(0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0);
            addAttr(2, 0, VK_FORMAT_R32G32_SFLOAT,    24);

            addBinding(1, 32, VK_VERTEX_INPUT_RATE_INSTANCE);
            addAttr(3, 1, VK_FORMAT_R32G32B32_SFLOAT, 0);   // iPos
            addAttr(4, 1, VK_FORMAT_R32_SFLOAT,       12);  // iLife
            break;
        }
    }
}

// 描画パスの添付先と頂点形式に合わせて固定機能の設定を組み、シェーダーと合わせてパイプラインを生成する。
bool VKPipeline::Create(VkDevice device,
                        VKRenderingFormats formats,
                        VkExtent2D extent,
                        const VKPipelineDesc& desc)
{
    Destroy();

    if (device == VK_NULL_HANDLE || !formats.Valid())
    {
        toy::LogError("[VKPipeline] Create failed: invalid device/formats");
        return false;
    }

    if (extent.width == 0 || extent.height == 0)
    {
        toy::LogError("[VKPipeline] Create failed: invalid extent");
        return false;
    }

    // A depth-only pass can use fixed-function depth without a fragment stage.
    const bool hasFragment = !desc.fsPath.empty();
    const bool depthOnly = formats.color == VK_FORMAT_UNDEFINED && desc.colorAttachmentCount == 0;
    if (desc.vsPath.empty() || (!hasFragment && !depthOnly))
    {
        toy::LogError("[VKPipeline] Create failed: shader path is empty");
        return false;
    }

    std::vector<uint8_t> vsBytes;
    if (!vkutil::ReadFileBinary(desc.vsPath, vsBytes))
    {
        toy::LogError("Cannot read shader %s", desc.vsPath.c_str());
        return false;
    }
    std::vector<uint8_t> fsBytes;
    if (hasFragment && !vkutil::ReadFileBinary(desc.fsPath, fsBytes))
    {
        toy::LogError("Cannot read shader %s", desc.fsPath.c_str());
        return false;
    }
    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attrs;
    BuildVertexInput(desc.layout, bindings, attrs);
#if TOY_REFLECT_ENABLED
    if (!reflection::Check(desc.vsPath, vsBytes, VK_SHADER_STAGE_VERTEX_BIT,
                           desc.setLayouts, desc.pushConstants, 0, attrs))
    {
        return false;
    }
    if (hasFragment && !reflection::Check(desc.fsPath, fsBytes, VK_SHADER_STAGE_FRAGMENT_BIT,
                           desc.setLayouts, desc.pushConstants))
    {
        return false;
    }
#endif
    mDevice = device;

    //----------------------------------------------------------
    // Shader modules
    //----------------------------------------------------------
    VkShaderModule vs = vkutil::CreateShaderModule(device, vsBytes);
    if (vs == VK_NULL_HANDLE)
    {
        toy::LogError("[VKPipeline] CreateShaderModule failed: %s", desc.vsPath.c_str());
        return false;
    }

    VkShaderModule fs = hasFragment ? vkutil::CreateShaderModule(device, fsBytes) : VK_NULL_HANDLE;
    if (hasFragment && fs == VK_NULL_HANDLE)
    {
        toy::LogError("[VKPipeline] CreateShaderModule failed: %s", desc.fsPath.c_str());
        vkDestroyShaderModule(device, vs, nullptr);
        return false;
    }

    //----------------------------------------------------------
    // Shader stages
    //----------------------------------------------------------
    VkPipelineShaderStageCreateInfo stages[2]{};

    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName  = "main";

    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName  = "main";

    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount   = static_cast<uint32_t>(bindings.size());
    vi.pVertexBindingDescriptions      = bindings.empty() ? nullptr : bindings.data();
    vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
    vi.pVertexAttributeDescriptions    = attrs.empty() ? nullptr : attrs.data();

    //----------------------------------------------------------
    // Input assembly
    //----------------------------------------------------------
    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType                  = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology               = desc.topology;
    ia.primitiveRestartEnable = VK_FALSE;

    //----------------------------------------------------------
    // Viewport / Scissor
    //----------------------------------------------------------
    VkPipelineViewportStateCreateInfo vp{};
    vp.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount  = 1;

    VkDynamicState dynStates[] =
    {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR
    };

    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates    = dynStates;

    //----------------------------------------------------------
    // Rasterizer
    //----------------------------------------------------------
    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType                   = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.depthClampEnable        = VK_FALSE;
    rs.rasterizerDiscardEnable = VK_FALSE;
    rs.polygonMode             = VK_POLYGON_MODE_FILL;
    rs.cullMode                = desc.cullMode;
    rs.frontFace               = desc.frontFace;
    rs.depthBiasEnable         = desc.depthBiasEnable ? VK_TRUE : VK_FALSE;
    rs.depthBiasConstantFactor = desc.depthBiasConstantFactor;
    rs.depthBiasClamp          = desc.depthBiasClamp;
    rs.depthBiasSlopeFactor    = desc.depthBiasSlopeFactor;
    rs.lineWidth               = 1.0f;

    //----------------------------------------------------------
    // Multisample
    //----------------------------------------------------------
    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    ms.sampleShadingEnable  = VK_FALSE;

    //----------------------------------------------------------
    // Depth stencil
    //----------------------------------------------------------
    VkPipelineDepthStencilStateCreateInfo ds{};
    ds.sType                 = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    ds.depthTestEnable       = desc.depthTest  ? VK_TRUE : VK_FALSE;
    ds.depthWriteEnable      = desc.depthWrite ? VK_TRUE : VK_FALSE;
    ds.depthCompareOp        = VK_COMPARE_OP_LESS_OR_EQUAL;
    ds.depthBoundsTestEnable = VK_FALSE;
    ds.stencilTestEnable     = VK_FALSE;

    //----------------------------------------------------------
    // Color blend
    //----------------------------------------------------------
    std::vector<VkPipelineColorBlendAttachmentState> blendAttachments;
    blendAttachments.resize(desc.colorAttachmentCount);

    for (uint32_t i = 0; i < desc.colorAttachmentCount; ++i)
    {
        auto& a = blendAttachments[i];
        a.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT |
            VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT |
            VK_COLOR_COMPONENT_A_BIT;

        switch (desc.blendMode)
        {
            case VKPipelineDesc::BlendMode::Opaque:
            {
                a.blendEnable = VK_FALSE;
                break;
            }

            case VKPipelineDesc::BlendMode::Alpha:
            {
                a.blendEnable         = VK_TRUE;
                a.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                a.colorBlendOp        = VK_BLEND_OP_ADD;
                // GL の SetAlphaBlendFactors と同じ式で合成し、描画元のアルファを二重に掛けない。
                a.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                a.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                a.alphaBlendOp        = VK_BLEND_OP_ADD;
                break;
            }

            case VKPipelineDesc::BlendMode::Additive:
            {
                a.blendEnable         = VK_TRUE;
                a.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
                a.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                a.colorBlendOp        = VK_BLEND_OP_ADD;
                a.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                a.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                a.alphaBlendOp        = VK_BLEND_OP_ADD;
                break;
            }
        }
    }

    VkPipelineColorBlendStateCreateInfo cb{};
    cb.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.logicOpEnable   = VK_FALSE;
    cb.attachmentCount = static_cast<uint32_t>(blendAttachments.size());
    cb.pAttachments    = blendAttachments.empty() ? nullptr : blendAttachments.data();

    if (!vkutil::CreatePipelineLayout(device, desc.setLayouts, desc.pushDescriptorSet,
                                      desc.pushConstants, mLayout, mSetLayouts))
    {
        vkDestroyShaderModule(device, vs, nullptr);
        vkDestroyShaderModule(device, fs, nullptr);
        Destroy();
        return false;
    }

    //----------------------------------------------------------
    // Graphics pipeline
    //----------------------------------------------------------
    VkGraphicsPipelineCreateInfo gp{};
    gp.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp.stageCount          = hasFragment ? 2 : 1;
    gp.pStages             = stages;
    gp.pVertexInputState   = &vi;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState      = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState   = &ms;
    gp.pDepthStencilState  = &ds;
    gp.pColorBlendState    = &cb;
    gp.pDynamicState       = &dyn;
    gp.layout              = mLayout;
    VkPipelineRenderingCreateInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    if (formats.color != VK_FORMAT_UNDEFINED)
    {
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachmentFormats = &formats.color;
    }
    rendering.depthAttachmentFormat = formats.depth;
    gp.pNext = &rendering;
    gp.subpass             = 0;

    VkResult vr = vkCreateGraphicsPipelines(device,
                                            VK_NULL_HANDLE,
                                            1,
                                            &gp,
                                            nullptr,
                                            &mPipeline);

    vkDestroyShaderModule(device, vs, nullptr);
    vkDestroyShaderModule(device, fs, nullptr);

    if (vr != VK_SUCCESS)
    {
        toy::LogError("[VKPipeline] vkCreateGraphicsPipelines failed: %d", static_cast<int>(vr));
        Destroy();
        return false;
    }

    return true;
}

void VKPipeline::Bind(VkCommandBuffer cmd) const
{
    if (!cmd || !mPipeline)
    {
        return;
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mPipeline);
}

} // namespace toy
