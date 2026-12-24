//======================================================================
// Render/VK/VKRenderer_Draw.cpp
//  描画パスに応じてワールド用と UI 用の SceneSet を切り替える。
//  スワップチェーンへ直接描く場合はワールドと UI で同じレンダーパスを共有する。
//  後続の描画が終わるまでパスを閉じず、フレーム終了前にまとめて閉じる。
//======================================================================
#include "../RenderGraph.h"
#include "Render/VK/VKPostMidTarget.h"
#include "Utils/Log.h"
#include "../BucketTraversal.h"
#include "Pipeline/VKPipelineResolver.h"
#include "Render/VK/VKPushConstants.h"
#include "Render/VK/VKRenderer.h"
#include "Render/VK/VKUtil.h"

#include "Render/RenderItemPayloads.h"
#include "Render/ResolvedMeshMaterial.h"
#include "Render/VK/Pipeline/VKPipeline.h"
#include "Render/VK/VKSceneRenderTarget.h"

#include "Asset/Geometry/VK/VKVertexArrayBackend.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"

#include <algorithm>
#include <cstring>

namespace toy
{

static void DrawGeometry(VKRenderer& renderer, VkCommandBuffer cmd, const RenderItem& it)
{
    if (it.indexCount > 0)
    {
        vkCmdDrawIndexed(cmd, it.indexCount, 1, 0, 0, 0);
    }
    else if (it.vertexCount > 0)
    {
        vkCmdDraw(cmd, it.vertexCount, 1, 0, 0);
    }
    else
    {
        return;
    }
    renderer.AddDrawCall();
}

static void StoreMat4(float out16[16], const Matrix4& m)
{
    std::memcpy(out16, &m, sizeof(float) * 16);
}

//--------------------------------------------------------------
// VertexArray bind (VK backend)
//--------------------------------------------------------------
// All graphics vertex bindings start at offset zero. Slot 1 survives single-buffer draws.
void VKRenderer::BindVertices(VkCommandBuffer cmd, VkBuffer vertex, VkBuffer instance)
{
    if (mBoundVertices[0] == vertex && (!instance || mBoundVertices[1] == instance))
    {
        ++mRenderStats.vk.vertexBindSkips;
        return;
    }
    mBoundVertices[0] = vertex;
    if (instance) mBoundVertices[1] = instance;
    constexpr VkDeviceSize offsets[2] {};
    vkCmdBindVertexBuffers(cmd, 0, instance ? 2 : 1, mBoundVertices.data(), offsets);
    ++mRenderStats.vk.vertexBindCount;
}

void VKRenderer::BindIndex(VkCommandBuffer cmd, VkBuffer buffer, VkIndexType type)
{
    if (mBoundIndex == buffer && mBoundIndexType == type)
    {
        ++mRenderStats.vk.indexBindSkips;
        return;
    }
    vkCmdBindIndexBuffer(cmd, buffer, 0, type);
    mBoundIndex = buffer;
    mBoundIndexType = type;
    ++mRenderStats.vk.indexBindCount;
}

bool VKRenderer::BindVertexArrayVK(VkCommandBuffer cmd, const GeometryHandle& gh)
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

    auto* backend = (VKVertexArrayBackend*)va->GetBackend();
    if (!backend)
    {
        return false;
    }

    VkBuffer vb = (VkBuffer)backend->GetVKVertexBuffer();
    if (vb == VK_NULL_HANDLE)
    {
        return false;
    }

    BindVertices(cmd, vb);

    VkBuffer ib = (VkBuffer)backend->GetVKIndexBuffer();
    if (ib != VK_NULL_HANDLE)
    {
        BindIndex(cmd, ib, (VkIndexType)backend->GetVKIndexType());
    }

    return true;
}

//--------------------------------------------------------------
// Color rendering helpers
//--------------------------------------------------------------
static inline bool IsValidExtent(const VkExtent2D& e)
{
    return e.width > 0 && e.height > 0;
}

void VKRenderer::BeginColorScope(render::Image output)
{
    VkCommandBuffer cmd = mFrame.Commands();
    vkutil::ColorTarget target{};
    const bool mid = output == render::Image::Mid;
    if (mid)
    {
        auto* rt = mPostResources.Mid();
        target = {rt->GetColorImage(), rt->GetColorView(), rt->GetExtent()};
    }
    else if (output == render::Image::Scene)
    {
        auto* rt = mPostResources.Scene();
        if (!rt)
        {
            return;
        }
        target = {rt->GetColorImage(), rt->GetColorView(), rt->GetExtent(),
                  rt->GetDepthImage(), rt->GetDepthView(), rt->GetDepthFormat()};
    }
    else
    {
        if (!IsValidExtent(mScreen.Extent()) || mFrame.ImageIndex() >= mScreen.ImageCount())
        {
            return;
        }
        target = {mScreen.Image(mFrame.ImageIndex()), mScreen.View(mFrame.ImageIndex()), mScreen.Extent(),
                  mScreen.DepthImage(), mScreen.DepthView(), mScreen.DepthFormat()};
    }
    const auto extent = target.extent;
    vkutil::BeginColorRendering(cmd, target, {{mClearColor.x, mClearColor.y, mClearColor.z, 1.0f}});
    mActiveColorImage = target.image;

    VkViewport vp{};
    vp.x = 0.0f;
    // The next post stage samples Mid without a vertical flip.
    vp.y = mid ? 0.0f : (float)extent.height;
    vp.width = (float)extent.width;
    vp.height = mid ? (float)extent.height : -(float)extent.height;
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);

    VkRect2D sc{};
    sc.offset = {0, 0};
    sc.extent = extent;
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void VKRenderer::EndColorScope(render::Image output)
{
    vkutil::EndColorRendering(mFrame.Commands(), mActiveColorImage, output == render::Image::Screen);
    mActiveColorImage = VK_NULL_HANDLE;
}

//======================================================================
// Passes
//======================================================================
void VKRenderer::DrawBackgroundPass()
{
    if (mFrameQueue.buckets.background2D.empty())
    {
        return;
    }
    if (mActiveColorImage)
    {
        DrawBucket_UI(mFrameQueue.buckets.background2D);
    }
}

void VKRenderer::DrawSkyPass()
{
    if (mContext.Device() == VK_NULL_HANDLE || mFrame.Count() == 0)
    {
        return;
    }

    if (mFrameQueue.buckets.sky.empty())
    {
        return;
    }

    if (!mActiveColorImage)
    {
        return;
    }

    DrawBucket_Sky(mFrameQueue.buckets.sky);
}

void VKRenderer::DrawWorldPass()
{
    if (mContext.Device() == VK_NULL_HANDLE || mFrame.Count() == 0)
    {
        return;
    }

    if (!mActiveColorImage)
    {
        return;
    }

    DrawBucket_World(mFrameQueue.buckets.worldOpaque);
    DrawBucket_World(mFrameQueue.buckets.effectPre);
    DrawBucket_World(mFrameQueue.buckets.worldTransparent);
    DrawBucket_World(mFrameQueue.buckets.effectOverlay);
}

void VKRenderer::DrawOverlayScreenPass()
{
    if (mContext.Device() == VK_NULL_HANDLE || mFrame.Count() == 0)
    {
        return;
    }

    if (mFrameQueue.buckets.overlayScreen.empty())
    {
        return;
    }

    if (!mActiveColorImage)
    {
        return;
    }

    DrawBucket_OverlayScreen(mFrameQueue.buckets.overlayScreen);
}

void VKRenderer::DrawFadePass()
{
    if (!mEnableFade)
    {
        return;
    }

    if (mContext.Device() == VK_NULL_HANDLE || mFrame.Count() == 0)
    {
        return;
    }

    if (!mActiveColorImage)
    {
        return;
    }

    if (!mFullScreenQuad)
    {
        return;
    }

    VkCommandBuffer cmd = mFrame.Commands();
    if (cmd == VK_NULL_HANDLE)
    {
        return;
    }

    GeometryHandle gh{};
    gh.ptr = mFullScreenQuad.get();

    if (!BindVertexArrayVK(cmd, gh))
    {
        return;
    }

    VKPipeline* pipe = mPipelines.Get("Fade");
    if (!pipe || !pipe->IsValid())
    {
        return;
    }

    BindPipeline(cmd, pipe);

    VKFadePC pc{};
    pc.colorAlpha[0] = mFadeColor.x;
    pc.colorAlpha[1] = mFadeColor.y;
    pc.colorAlpha[2] = mFadeColor.z;
    pc.colorAlpha[3] = mFadeAlpha;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(VKFadePC), &pc);

    vkCmdDrawIndexed(cmd, 6, 1, 0, 0, 0);

    AddDrawCall();
}

void VKRenderer::DrawUIPass()
{
    if (!mActiveColorImage)
    {
        return;
    }

    DrawBucket_UI(mFrameQueue.buckets.ui);
}

//======================================================================
// DrawItem
//======================================================================
void VKRenderer::BindPipeline(VkCommandBuffer cmd, const VKPipeline* pipe)
{
    if (mBoundPipeline == pipe->GetPipeline())
    {
        ++mRenderStats.vk.pipelineBindSkips;
        return;
    }
    pipe->Bind(cmd);
    // Only reuse descriptors within one pipeline layout. Push descriptors use a separate set.
    mBoundSets = {};
    mBoundPipeline = pipe->GetPipeline();
    ++mRenderStats.vk.pipelineBindCount;
}

void VKRenderer::BindSets(VkCommandBuffer cmd, VkPipelineLayout layout, uint32_t first, uint32_t count,
                          const VkDescriptorSet* sets)
{
    auto begin = mBoundSets.begin() + first;
    if (std::equal(sets, sets + count, begin))
    {
        ++mRenderStats.vk.descriptorBindSkips;
        return;
    }
    std::copy_n(sets, count, begin);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, first, count, sets, 0, nullptr);
    ++mRenderStats.vk.descriptorBindCount;
}

void VKRenderer::DrawItem(const RenderItem& it, RenderPass pass, int cascadeIndex)
{
    if (mContext.Device() == VK_NULL_HANDLE || mFrame.Count() == 0)
    {
        return;
    }

    VkCommandBuffer cmd = mFrame.Commands();
    if (cmd == VK_NULL_HANDLE)
    {
        return;
    }

    if (it.type == RenderItemType::PointCloud && it.gpuInstanceVB)
    {
        const auto buffer = reinterpret_cast<VkBuffer>(it.gpuInstanceVB);
        BindVertices(cmd, buffer);
    }
    else if (it.type != RenderItemType::Particle)
    {
        if (!BindVertexArrayVK(cmd, it.geometry))
        {
            return; // バインド失敗 — stale/null バッファで DrawCall を発行しない
        }
    }

    //----------------------------------------------------------
    // SceneSet 選択（World / UI / Shadow）
    //----------------------------------------------------------
    const bool isUI = (pass == RenderPass::UI);
    const bool isShadow = (pass == RenderPass::Shadow);

    VkDescriptorSet sceneSet = VK_NULL_HANDLE;

    if (isShadow)
    {
        if (cascadeIndex < 0 || cascadeIndex >= kShadowMapCount)
        {
            return;
        }
        sceneSet = mShadow.SceneSet(cascadeIndex, mFrame.Index());
        if (sceneSet == VK_NULL_HANDLE)
        {
            return;
        }
    }
    else if (isUI)
    {
        sceneSet = mSceneUniformUI.GetSet(mFrame.Index());
        if (sceneSet == VK_NULL_HANDLE)
        {
            return;
        }
    }
    else
    {
        if (mIsDrawingCapture)
        {
            sceneSet = mCapture.Set(mFrame.Index());
            if (sceneSet == VK_NULL_HANDLE)
            {
                return;
            }
        }
        else
        {
            sceneSet = mSceneUniformWorld.GetSet(mFrame.Index());
            if (sceneSet == VK_NULL_HANDLE)
            {
                return;
            }
        }
    }

    const auto& handle = it.pipeline;
    const bool gathered = pass == it.pass && handle.IsValidVK() && handle.vkResolvedName;
    const auto pipeline = gathered
        ? VKResolvedPipeline{handle.vkResolvedName, static_cast<VKPipeline*>(handle.ptrVKPipeline)}
        : VKPipelineResolver::Resolve(mPipelines, it, pass);
    if (!pipeline.pipe)
    {
        return;
    }

    // タイプ別 private ヘルパーへ委譲
    if (isShadow)
    {
        DrawItem_Shadow(cmd, it, sceneSet, pipeline);
        return;
    }

    switch (it.type)
    {
        case RenderItemType::Sprite:
            DrawItem_Sprite(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::Mesh:
            DrawItem_Mesh(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::SkinnedMesh:
            DrawItem_SkinnedMesh(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::UnlitMesh:
        case RenderItemType::UnlitQuad:
            DrawItem_UnlitQuad(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::Ocean:
            DrawItem_Ocean(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::SkyDome:
            DrawItem_SkyDome(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::Overlay:
            DrawItem_Overlay(cmd, it, pipeline);
            break;
        case RenderItemType::Debug:
            DrawItem_Debug(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::Surface:
            DrawItem_Surface(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::PointCloud:
            DrawItem_PointCloud(cmd, it, sceneSet, pipeline);
            break;
        case RenderItemType::Particle:
            DrawItem_Particle(cmd, it, sceneSet, pipeline);
            break;
    }
}

//==============================================================
// DrawItem_Shadow
//==============================================================
void VKRenderer::DrawItem_Shadow(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet, VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    BindPipeline(cmd, pipe);

    if (it.type == RenderItemType::Mesh)
    {
        BindSets(cmd, pipe->GetPipelineLayout(), 0, 1, &sceneSet);

        VKShadowPC pc{};
        StoreMat4(pc.world, it.world);

        vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VKShadowPC), &pc);

        DrawGeometry(*this, cmd, it);
        return;
    }

    if (it.type == RenderItemType::SkinnedMesh)
    {
        VkDescriptorSet skinnedSet = AcquireSkinnedSet(it.matrixPalette, (uint32_t)it.paletteCount, pipeline);
        if (skinnedSet == VK_NULL_HANDLE)
        {
            return;
        }

        const auto layout = pipe->GetPipelineLayout();
        BindSets(cmd, layout, 0, 1, &sceneSet);
        BindSets(cmd, layout, 2, 1, &skinnedSet);

        VKShadowPC pc{};
        StoreMat4(pc.world, it.world);

        vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VKShadowPC), &pc);

        DrawGeometry(*this, cmd, it);
    }
}

bool VKRenderer::BindTextured(VkCommandBuffer cmd, VKResolvedPipeline pipeline, VkDescriptorSet scene,
                              const Texture* texture, VkDescriptorSet shadow, VkDescriptorSet palette)
{
    BindPipeline(cmd, pipeline.pipe);
    const auto layout = pipeline.pipe->GetPipelineLayout();
    BindSets(cmd, layout, 0, 1, &scene);
    if (shadow)
    {
        const VkDescriptorSet sets[] = {palette, shadow};
        if (palette)
        {
            BindSets(cmd, layout, 2, 2, sets);
        }
        else
        {
            BindSets(cmd, layout, 3, 1, &shadow);
        }
    }
    return PushBaseMap(cmd, layout, texture);
}

//==============================================================
// DrawItem_Sprite
//==============================================================
void VKRenderer::DrawItem_Sprite(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet, VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    if (!BindTextured(cmd, pipeline, sceneSet, it.texture.ptr))
    {
        return;
    }

    Vector3 color(1, 1, 1);
    float alpha = 1.0f;
    Vector2 uvOffset(0.0f, 0.0f);
    Vector2 uvScale (1.0f, 1.0f);
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const SpritePayload& sp = GetSpritePayload(it.payloadIndex);
        color    = sp.color;
        alpha    = sp.alpha;
        uvOffset = sp.uvOffset;
        uvScale  = sp.uvScale;
    }

    VKSpritePC pc{};
    StoreMat4(pc.world, it.world);
    pc.colorAlpha[0] = color.x;
    pc.colorAlpha[1] = color.y;
    pc.colorAlpha[2] = color.z;
    pc.colorAlpha[3] = alpha;
    pc.uvRect[0] = uvOffset.x;
    pc.uvRect[1] = uvOffset.y;
    pc.uvRect[2] = uvScale.x;
    pc.uvRect[3] = uvScale.y;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(VKSpritePC), &pc);

    DrawGeometry(*this, cmd, it);
}

static void PushMeshMaterial(VkCommandBuffer cmd, VkPipelineLayout layout, const Matrix4& world,
                             const ResolvedMeshMaterial& m)
{
    VKMeshPC pc{};
    StoreMat4(pc.world, world);
    pc.baseColor_useTex[0] = m.baseColor.x;
    pc.baseColor_useTex[1] = m.baseColor.y;
    pc.baseColor_useTex[2] = m.baseColor.z;
    pc.baseColor_useTex[3] = m.useTexture ? (m.repeatUV ? 2.f : 1.f) : 0.f;
    pc.misc[0] = m.specPower;
    pc.misc[1] = m.toon ? 1.f : 0.f;
    pc.misc[2] = m.overrideEnabled ? 1.f : 0.f;
    pc.misc[3] = m.opacity;
    pc.overrideColor[0] = m.overrideColor.x;
    pc.overrideColor[1] = m.overrideColor.y;
    pc.overrideColor[2] = m.overrideColor.z;
    pc.overrideColor[3] = m.groundParam;
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(pc), &pc);
}

//==============================================================
// DrawItem_Mesh
//==============================================================
void VKRenderer::DrawItem_Mesh(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                               VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    VkDescriptorSet shadowSet = mShadow.SampleSet(mFrame.Index());
    if (shadowSet == VK_NULL_HANDLE)
    {
        return;
    }

    const auto material = ResolveMeshMaterial(it.material.ptr,
        it.payloadIndex == RenderItem::kInvalidPayload ? nullptr : &GetMeshPayload(it.payloadIndex));
    if (!BindTextured(cmd, pipeline, sceneSet, material.useTexture ? material.map : nullptr,
                      shadowSet))
    {
        return;
    }
    PushMeshMaterial(cmd, pipe->GetPipelineLayout(), it.world, material);
    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_SkinnedMesh
//==============================================================
void VKRenderer::DrawItem_SkinnedMesh(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                      VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    VkDescriptorSet shadowSet = mShadow.SampleSet(mFrame.Index());
    if (shadowSet == VK_NULL_HANDLE)
    {
        return;
    }

    VkDescriptorSet skinnedSet = AcquireSkinnedSet(it.matrixPalette, (uint32_t)it.paletteCount, pipeline);
    if (skinnedSet == VK_NULL_HANDLE)
    {
        return;
    }

    const auto material = ResolveMeshMaterial(it.material.ptr,
        it.payloadIndex == RenderItem::kInvalidPayload ? nullptr : &GetSkinnedMeshPayload(it.payloadIndex));
    if (!BindTextured(cmd, pipeline, sceneSet, material.useTexture ? material.map : nullptr,
                      shadowSet, skinnedSet))
    {
        return;
    }
    PushMeshMaterial(cmd, pipe->GetPipelineLayout(), it.world, material);
    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_UnlitQuad
//==============================================================
void VKRenderer::DrawItem_UnlitQuad(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                    VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    if (!BindTextured(cmd, pipeline, sceneSet, it.texture.ptr))
    {
        return;
    }

    const UnlitQuadPayload payload = it.payloadIndex == RenderItem::kInvalidPayload
        ? UnlitQuadPayload{} : GetUnlitQuadPayload(it.payloadIndex);
    VKUnlitQuadPC pc{};
    StoreMat4(pc.world, it.world);
    pc.tintAlpha[0] = payload.tint.x;
    pc.tintAlpha[1] = payload.tint.y;
    pc.tintAlpha[2] = payload.tint.z;
    pc.tintAlpha[3] = payload.alpha;
    pc.alphaMask = payload.alphaMask;
    pc.fogMode = payload.useFog ? (it.blend == BlendMode::Additive ? 2 : 1) : 0;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(VKUnlitQuadPC), &pc);

    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_Ocean
//==============================================================
void VKRenderer::DrawItem_Ocean(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    if (!BindTextured(cmd, pipeline, sceneSet, it.texture.ptr))
    {
        return;
    }
    const auto center = it.world.GetTranslation();
    VKOceanPC pc{{center.x, center.y, center.z, it.world.GetScale().x}, {}};
    pc.surface = GetOceanPayload(it.payloadIndex);
    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(),
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_SkyDome
//==============================================================
void VKRenderer::DrawItem_SkyDome(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                  VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    VkDescriptorSet skySet = mSkyUniform.GetSet(mFrame.Index());
    if (skySet == VK_NULL_HANDLE)
    {
        return;
    }

    SkyDomePayload sky{};
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        sky = GetSkyDomePayload(it.payloadIndex);
    }

    UpdateSkyUBO(sky, it.world);

    BindPipeline(cmd, pipe);
    VkDescriptorSet sets[2] = {sceneSet, skySet};
    BindSets(cmd, pipe->GetPipelineLayout(), 0, 2, sets);

    VKSkyPC pc{};
    StoreMat4(pc.world, it.world);
    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VKSkyPC), &pc);

    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_Overlay
//==============================================================
void VKRenderer::DrawItem_Overlay(VkCommandBuffer cmd, const RenderItem& it, VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    VkDescriptorSet overlaySet = mOverlayUniform.GetSet(mFrame.Index());
    if (overlaySet == VK_NULL_HANDLE)
    {
        return;
    }

    OverlayPayload op{};
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        op = GetOverlayPayload(it.payloadIndex);
    }

    UpdateOverlayUBO(op);

    BindPipeline(cmd, pipe);
    // set=1 のみ使用する設計
    BindSets(cmd, pipe->GetPipelineLayout(), 1, 1, &overlaySet);

    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_Debug
//==============================================================
void VKRenderer::DrawItem_Debug(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    BindPipeline(cmd, pipe);
    BindSets(cmd, pipe->GetPipelineLayout(), 0, 1, &sceneSet);

    Vector3 color(1, 1, 1);
    float alpha = 1.0f, useLight = 0.0f;
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        const DebugPayload& dp = GetDebugPayload(it.payloadIndex);
        color = dp.color;
        alpha = dp.alpha;
    }

    VKDebugPC pc{};
    StoreMat4(pc.world, it.world);
    pc.color[0] = color.x;
    pc.color[1] = color.y;
    pc.color[2] = color.z;
    pc.color[3] = alpha;
    pc.params[0] = useLight;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(VKDebugPC), &pc);

    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_Surface
//==============================================================
void VKRenderer::DrawItem_Surface(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                  VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    if (!BindTextured(cmd, pipeline, sceneSet, it.texture.ptr))
    {
        return;
    }

    SurfacePayload sp{};
    if (it.payloadIndex != RenderItem::kInvalidPayload)
    {
        sp = GetSurfacePayload(it.payloadIndex);
    }

    VKSurfacePC pc{};
    StoreMat4(pc.world, it.world);
    pc.tintOpacity[0] = sp.tint.x;
    pc.tintOpacity[1] = sp.tint.y;
    pc.tintOpacity[2] = sp.tint.z;
    pc.tintOpacity[3] = sp.opacity;
    pc.params0[0] = sp.flipX ? 1.0f : 0.0f;
    pc.params0[1] = sp.flipY ? 1.0f : 0.0f;
    pc.params0[2] = static_cast<float>(sp.mode);
    pc.params0[3] = sp.scanlineStrength;
    pc.params1[0] = sp.time;
    pc.params1[1] = 0.02f;
    pc.params1[2] = 0.35f;
    pc.params1[3] = 2.0f;
    pc.params2[0] = 1.0f;
    pc.params2[1] = 0.0f;
    pc.params2[2] = 0.0f;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(VKSurfacePC), &pc);

    DrawGeometry(*this, cmd, it);
}

//==============================================================
// DrawItem_PointCloud
//==============================================================
void VKRenderer::DrawItem_PointCloud(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                     VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    BindPipeline(cmd, pipe);
    BindSets(cmd, pipe->GetPipelineLayout(), 0, 1, &sceneSet);
    const float params[] = {1.f / GetScreenWidth(), 1.f / GetScreenHeight(), it.pointOpacity, 0.f};
    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0,
                       sizeof(params), params);
    vkCmdDraw(cmd, 6, it.instanceCount, 0, 0);
    AddDrawCall();
}

//==============================================================
// DrawItem_Particle
//==============================================================
void VKRenderer::DrawItem_Particle(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                                   VKResolvedPipeline pipeline)
{
    auto* pipe = pipeline.pipe;
    if (sceneSet == VK_NULL_HANDLE)
    {
        return;
    }
    if (it.payloadIndex == RenderItem::kInvalidPayload)
    {
        return;
    }
    if (it.gpuInstanceVB == 0)
    {
        return;
    }

    // Particle だけは generic bind を使わず、binding0/1 を両方 bind する
    const VertexArray* va = it.geometry.ptr;
    if (!va)
    {
        return;
    }

    auto* backend = (VKVertexArrayBackend*)va->GetBackend();
    if (!backend)
    {
        return;
    }

    VkBuffer quadVB = (VkBuffer)backend->GetVKVertexBuffer();
    VkBuffer quadIB = (VkBuffer)backend->GetVKIndexBuffer();
    if (quadVB == VK_NULL_HANDLE || quadIB == VK_NULL_HANDLE)
    {
        return;
    }

    const ParticlePayload& pp = GetParticlePayload(it.payloadIndex);

    if (!BindTextured(cmd, pipeline, sceneSet, it.texture.ptr))
    {
        return;
    }

    VKParticlePC pc{};
    pc.cameraRight[0] = pp.cameraRight.x;
    pc.cameraRight[1] = pp.cameraRight.y;
    pc.cameraRight[2] = pp.cameraRight.z;
    pc.cameraRight[3] = pp.tint.x;
    pc.cameraUp[0] = pp.cameraUp.x;
    pc.cameraUp[1] = pp.cameraUp.y;
    pc.cameraUp[2] = pp.cameraUp.z;
    pc.cameraUp[3] = pp.tint.y;
    pc.params[0] = pp.particleSize;
    pc.params[1] = pp.particleLifeMax;
    pc.params[2] = pp.tint.z;
    pc.params[3] = pp.opacity;

    vkCmdPushConstants(cmd, pipe->GetPipelineLayout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(VKParticlePC), &pc);

    VkBuffer instanceVB = reinterpret_cast<VkBuffer>(it.gpuInstanceVB);
    BindVertices(cmd, quadVB, instanceVB);
    BindIndex(cmd, quadIB, static_cast<VkIndexType>(backend->GetVKIndexType()));

    vkCmdDrawIndexed(cmd, it.indexCount, static_cast<uint32_t>(it.instanceCount), 0, 0, 0);
    AddDrawCall();
}

PipelineHandle VKRenderer::GetDrawPipeline(const RenderItem& item, const std::string&)
{
    const auto selected = VKPipelineResolver::Resolve(mPipelines, item, item.pass);
    PipelineHandle handle{};
    handle.backend = PipelineBackend::VK;
    handle.ptrVKPipeline = selected.pipe;
    handle.vkResolvedName = selected.name;
    return handle;
}

PipelineHandle VKRenderer::GetPipelineHandle(const std::string& name)
{
    PipelineHandle h{};
    h.backend = PipelineBackend::VK;
    h.ptrVKPipeline = mPipelines.Get(name.c_str());
    return h;
}

uint64_t VKRenderer::GetPipelineSortKey(const PipelineHandle& h) const
{
    return reinterpret_cast<uint64_t>(h.ptrVKPipeline);
}

//------------------------------------------------------------------------------
// UI bucket draw
//------------------------------------------------------------------------------
void VKRenderer::DrawBucket_UI(const std::vector<uint32_t>& bucket)
{
    mFrameQueue.ForEachInBucket(bucket, [&](const RenderItem& it) {
        if (!render::IsUI(it))
        {
            return;
        }
        DrawItem(it, RenderPass::UI, -1);
    });
}

//------------------------------------------------------------------------------
// Sky bucket draw
//------------------------------------------------------------------------------
void VKRenderer::DrawBucket_Sky(const std::vector<uint32_t>& bucket)
{
    mFrameQueue.ForEachInBucket(bucket, [&](const RenderItem& it) {
        if (it.type != RenderItemType::SkyDome)
        {
            return;
        }
        DrawItem(it, RenderPass::World, -1);
    });
}

//------------------------------------------------------------------------------
// OverlayScreen bucket draw
//------------------------------------------------------------------------------
void VKRenderer::DrawBucket_OverlayScreen(const std::vector<uint32_t>& bucket)
{
    mFrameQueue.ForEachInBucket(bucket, [&](const RenderItem& it) {
        if (it.type != RenderItemType::Overlay)
        {
            return;
        }
        DrawItem(it, RenderPass::World, -1);
    });
}

} // namespace toy
