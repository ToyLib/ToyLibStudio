//======================================================================
// Render/VK/VKRenderer_PostEffect.cpp
//
// PostEffect
//  1 段だけならシーン画像を直接画面に合成する。
//  2 段の場合は stage0 の結果を中間画像に保存し、stage1 から参照する。
//  各段の入力画像は描画直前にコマンドバッファへ記録する。
//======================================================================

#include "../RenderGraph.h"
#include "Utils/Log.h"
#include "Render/VK/VKPushConstants.h"
#include "Render/VK/VKRenderer.h"
#include "Render/VK/VKUtil.h"

#include "Asset/Geometry/VK/VKVertexArrayBackend.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Texture.h"
#include "Render/VK/Pipeline/VKPipeline.h"
#include "Render/VK/VKPostMidTarget.h"
#include "Render/VK/VKSceneRenderTarget.h"
#include "Render/VK/VKTextureGPU.h"

#include <SDL3/SDL.h>

namespace toy
{

//--------------------------------------------------------------
// VertexArray bind helper
//--------------------------------------------------------------
static bool BindVertexArrayVK_Post(VkCommandBuffer cmd, const GeometryHandle& gh)
{
    if (!cmd)
    {
        return false;
    }

    const VertexArray* va = gh.ptr;
    if (!va)
    {
        return false;
    }

    auto* backend = static_cast<const VKVertexArrayBackend*>(va->GetBackend());
    if (!backend)
    {
        return false;
    }

    VkBuffer vb = static_cast<VkBuffer>(backend->GetVKVertexBuffer());
    if (vb == VK_NULL_HANDLE)
    {
        return false;
    }

    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);

    VkBuffer ib = static_cast<VkBuffer>(backend->GetVKIndexBuffer());
    if (ib != VK_NULL_HANDLE)
    {
        vkCmdBindIndexBuffer(cmd, ib, 0, static_cast<VkIndexType>(backend->GetVKIndexType()));
    }

    return true;
}

//--------------------------------------------------------------
// DrawPostEffectPass
//--------------------------------------------------------------
void VKRenderer::DrawPostEffectPass(const PostEffectStage& stage, render::Image source, render::Image output)
{
    auto input = source == render::Image::Mid ? mPostResources.Mid()->GetColorTexture()
                                               : mPostResources.Scene()->GetColorTexture();
    const auto* gpu = input ? dynamic_cast<const VKTextureGPU*>(input->GetGPU()) : nullptr;
    auto* pipe = mPipelines.Get(output == render::Image::Mid ? "PostEffectMid" : "PostEffect");
    if (!gpu || !gpu->GetSampler() || !gpu->GetImageView() || !pipe || !pipe->IsValid())
    {
        toy::LogError("[PostEffect] Invalid stage resources");
        return;
    }
    VkCommandBuffer cmd = mFrame.Commands();
    GeometryHandle gh{};
    gh.ptr = mFullScreenQuad.get();
    const float timeSec = static_cast<float>(SDL_GetTicks()) * 0.001f;
    if (!BindVertexArrayVK_Post(cmd, gh))
    {
        return;
    }

    BindPipeline(cmd, pipe);

    const VkDescriptorImageInfo image{gpu->GetSampler(), gpu->GetImageView(),
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    vkutil::CmdPushSampledImage(cmd, pipe->GetPipelineLayout(), 0, image);

    VKPostEffectPC pc{};
    pc.params0[0] = static_cast<float>(stage.type);
    pc.params0[1] = stage.intensity;
    pc.params0[2] = timeSec;
    // flipY: SceneRTを直接サンプルする最初のステージだけ補正が要る。
    // 中間RTは非反転ビューポートで焼いているので、それを読む後段はflip不要。
    pc.params0[3] = (source == render::Image::Scene) ? 1.0f : 0.0f;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(VKPostEffectPC), &pc);

    vkCmdDrawIndexed(cmd, 6, 1, 0, 0, 0);

    AddDrawCall();
}

} // namespace toy
