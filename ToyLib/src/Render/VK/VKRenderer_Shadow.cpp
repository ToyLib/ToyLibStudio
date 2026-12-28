//======================================================================
// Render/VK/VKRenderer_Shadow.cpp
//
// 各カスケードのライトビュー射影行列を UBO に転送し、影を落とす項目だけを深度画像へ描く。
// 描画終了時に画像を読み取り用に戻し、後続のシーン描画から参照できるようにする。
//======================================================================

#include "Utils/Log.h"
#include "Render/VK/VKRenderer.h"
#include "Pipeline/VKMeshPipelineNames.h"
#include "Render/VK/VKShaderTypes.h"

#include "../ShadowCamera.h"
#include "Render/LightingManager.h"
#include "Render/VK/Pipeline/VKPipeline.h"
#include "Render/VK/VKUtil.h"

#include <algorithm>
#include <cstring>

namespace toy
{

//--------------------------------------------------------------
// Shadow resource initialization
//--------------------------------------------------------------
bool VKRenderer::CreateShadowResources()
{
    auto* sprite = mPipelines.Get("Sprite");
    auto* mesh = mPipelines.Get(vkmesh::Mesh);
    const VkExtent2D extent{static_cast<uint32_t>(std::max(1, mShadowFBOWidth)),
                            static_cast<uint32_t>(std::max(1, mShadowFBOHeight))};
    if (!sprite || !mesh ||
        !mShadow.Create(extent, mDescPool, mFrame.Count(), sprite->GetSetLayout(0), mesh->GetSetLayout(3)))
    {
        return false;
    }

    // Shadow maps may be sampled before the first enabled shadow pass.
    auto cmd = BeginOneTimeCommands();
    if (!cmd)
    {
        return false;
    }
    mShadow.InitializeLayouts(cmd);
    return EndOneTimeCommands(cmd);
}

void VKRenderer::UpdateShadowLightMatrices()
{
    if (!mShadow.Ready())
    {
        return;
    }

    const Vector3 camPos = mInvView.GetTranslation();

    Vector3 camForward = mInvView.GetZAxis();
    if (camForward.LengthSq() < 1.0e-6f)
    {
        camForward = Vector3(0, 0, 1);
    }
    camForward.Normalize();

    DirectionalLight dir{};
    if (auto lm = GetLightingManager())
    {
        dir = lm->GetDirectionalLight();
    }
    Vector3 lightDir = dir.GetDirection();
    if (lightDir.LengthSq() < 1.0e-6f)
    {
        lightDir = Vector3(0, -1, 0);
    }
    lightDir.Normalize();

    const ShadowCamera camera{
        .width = mShadowOrthoWidth,
        .height = mShadowOrthoHeight,
        .nearPlane = mShadowNear,
        .farPlane = mShadowFar,
        .lightDistance = std::max(mShadowOrthoWidth, mShadowOrthoHeight) * 2.0f
    };
    const auto matrices = camera.Build(camPos, camForward, lightDir);
    for (int i = 0; i < kShadowCascadeCount; ++i)
    {
        mLightVP[i] = matrices[i];
    }
}

Matrix4 VKRenderer::GetLightSpaceMatrix(int cascadeIndex) const
{
    if (cascadeIndex < 0 || cascadeIndex >= kShadowMapCount || !mShadow.Ready())
    {
        return Matrix4::Identity;
    }
    if (cascadeIndex >= kShadowCascadeCount)
    {
        return mSpotShadowVP[cascadeIndex - kShadowCascadeCount];
    }
    return mLightVP[cascadeIndex];
}

void VKRenderer::UpdateShadowSceneUBO(int cascadeIndex)
{
    if (cascadeIndex < 0 || cascadeIndex >= kShadowMapCount || !mShadow.Ready())
    {
        return;
    }
    if (mFrame.Count() == 0 || mFrame.Index() >= mFrame.Count())
    {
        return;
    }

    // cascade別 [frame] に書く
    VKShadowSceneUBO ubo{};
    std::memcpy(ubo.lightVP, GetLightSpaceMatrix(cascadeIndex).GetAsFloatPtr(), sizeof(ubo.lightVP));

    mShadow.Upload(cascadeIndex, mFrame.Index(), ubo);
}

//--------------------------------------------------------------
// Shadow pass
//--------------------------------------------------------------
void VKRenderer::DrawShadowPass()
{
    if (mContext.Device() == VK_NULL_HANDLE)
    {
        return;
    }
    if (mFrame.Count() == 0)
    {
        return;
    }

    if (!mShadow.Ready())
    {
        return;
    }
    if (mShadow.Extent().width == 0 || mShadow.Extent().height == 0)
    {
        return;
    }

    VkCommandBuffer cmd = mFrame.Commands();
    if (cmd == VK_NULL_HANDLE)
    {
        return;
    }

    // ライト行列は UpdateShadowLightMatrices()（BuildFrameQueue 内）で計算済み

    for (int ci = 0; ci < mActiveShadowMaps; ++ci)
    {
        const auto extent = mShadow.Extent(ci);
        mShadow.BeginWrite(cmd, ci);
        UpdateShadowSceneUBO(ci);

        //------------------------------------------------------
        // (C) begin shadow renderpass (depth-only)
        //------------------------------------------------------
        VkClearValue clear{};
        clear.depthStencil.depth = 1.0f;
        clear.depthStencil.stencil = 0;

        VkRenderingAttachmentInfo depth{};
        depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depth.imageView = mShadow.View(ci);
        depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.clearValue = clear;

        VkRenderingInfo rendering{};
        rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        rendering.renderArea.extent = extent;
        rendering.layerCount = 1;
        rendering.pDepthAttachment = &depth;
        vkCmdBeginRendering(cmd, &rendering);

        VkViewport vp{};
        vp.x = 0.0f;
        vp.y = 0.0f;
        vp.width = (float)extent.width;
        vp.height = (float)extent.height;
        vp.minDepth = 0.0f;
        vp.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &vp);

        VkRect2D sc{};
        sc.offset = {0, 0};
        sc.extent = extent;
        vkCmdSetScissor(cmd, 0, 1, &sc);

        //------------------------------------------------------
        // (D) draw shadow casters
        //------------------------------------------------------
        // カスケードごとに選別された描画項目と、対応する行列の番号を組にして渡す。
        DrawBucket_Shadow(mFrameQueue.buckets.shadowCaster[ci], ci);

        vkCmdEndRendering(cmd);
        mShadow.FinishWrite(cmd, ci);
    }
}

void VKRenderer::RestoreAfterShadowPass()
{
    // メイン視点の選別と全ライト行列が確定した時点で一度だけ転送する。
    UpdateSceneUBO_World();
}
} // namespace toy
