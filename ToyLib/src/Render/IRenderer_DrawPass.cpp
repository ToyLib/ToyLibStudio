//==============================================================================
// IRenderer_DrawPass.cpp
//  - 描画パスの実行、視点ごとのキュー構築の呼び出し
//==============================================================================

#include "BucketTraversal.h"
#include "RenderGraph.h"
#include "Utils/Log.h"
#include <cstdlib>
#include "MeshShader.h"
#include "FrameQueueBuilder.h"
#include "ShadowCamera.h"
#include <cstring>
#include "Render/IRenderer.h"
#include "Render/LightingManager.h"
#include "Render/IRenderOverlay.h"
#include <utility>

namespace toy {

static const char* StandardGLProgram(const RenderItem& item)
{
    switch (item.type)
    {
    case RenderItemType::Mesh:
    case RenderItemType::SkinnedMesh:
        return MeshProgramName(SelectMeshShader(item.type, item.pass));
    case RenderItemType::Sprite:     return "Sprite";
    case RenderItemType::UnlitMesh:
    case RenderItemType::UnlitQuad:  return "UnlitQuad";
    case RenderItemType::Particle:   return "Particle";
    case RenderItemType::SkyDome:    return "SkyDome";
    case RenderItemType::Overlay:    return "WeatherOverlay";
    case RenderItemType::Debug:      return "UnlitWire";
    case RenderItemType::Surface:    return "RenderSurface";
    case RenderItemType::Ocean:      return "Ocean";
    case RenderItemType::PointCloud: return "PointCloud";
    }
    return nullptr;
}

PipelineHandle IRenderer::GetDrawPipeline(const RenderItem& item, const std::string& glProgram)
{
    if (item.pass == RenderPass::Shadow &&
        item.type != RenderItemType::Mesh && item.type != RenderItemType::SkinnedMesh)
    {
        return {};
    }
    if (!glProgram.empty())
    {
        return GetPipelineHandle(glProgram);
    }
    const auto* name = StandardGLProgram(item);
    return name ? GetPipelineHandle(name) : PipelineHandle{};
}

//==============================================================================
// Bucket draw helpers
//  - bucket は「mFrameQueue.queue.Items() の index 配列」
//  - 各 Pass は bucket を走査して対応する RenderItem を描画する
//==============================================================================

void IRenderer::DrawBucket_World(const std::vector<uint32_t>& bucket)
{
    mFrameQueue.ForEachInBucket(bucket, [&](const RenderItem& it) {
        DrawItem(it, RenderPass::World, -1);
    });
}

void IRenderer::DrawBucket_Shadow(const std::vector<uint32_t>& bucket, int cascadeIndex)
{
    mFrameQueue.ForEachInBucket(bucket, [&](const RenderItem& it) {
        if (render::IsUI(it))
        {
            return;
        }
        DrawItem(it, RenderPass::Shadow, cascadeIndex);
    });
}


//==============================================================================
// Main Draw
//==============================================================================
void IRenderer::Draw(IRenderOverlay* overlay)
{
    mRenderStats = {};

    size_t accepted = 0;
    std::erase_if(mSceneCaptureQueue, [&](const auto& req) {
        if (!AcceptCapture(req, accepted))
        {
            return true;
        }
        ++accepted;
        return false;
    });
    const bool sky = !mLightingManager || mLightingManager->IsAtmosphereEnabled();
    if (!mGraph->Build(mSceneCaptureQueue, IsShadowEnabled(), sky, mPost, overlay != nullptr))
    {
        LogWarn("[RenderGraph] %s", mGraph->Error().c_str());
        mSceneCaptureQueue.clear();
        return;
    }
    if (const char* dump = std::getenv("TOY_DUMP_RENDER_GRAPH"); dump && *dump == '1')
    {
        Log("[RenderGraph] %s", mGraph->Dump().c_str());
    }

    // Finish validation before acquiring any swapchain image.
    if (!BeginFrame())
    {
        mSceneCaptureQueue.clear();
        return;
    }

    using render::Pass;
    using render::Image;
    const bool grouped = mProfiler && mProfiler->Profile().groupColorScopes;
    bool timed = false;
    for (auto id : mGraph->Order())
    {
        const auto& node = mGraph->Get(id);
        if (mProfiler && node.pass != Pass::Queue && node.pass != Pass::Restore && node.pass != Pass::Present)
        {
            if (grouped && node.begin != Image::Invalid)
            {
                const char* label = node.pass == Pass::Background
                    ? (node.begin == Image::Scene ? "Scene" : "Scene + UI")
                    : (node.begin == Image::Mid ? "Post" : "Post + UI");
                timed = mProfiler->BeginPass(label, node.pass == Pass::Post ? int(node.index) : -1);
            }
            else if (!grouped || node.pass == Pass::Capture || node.pass == Pass::Shadow)
            {
                timed = mProfiler->BeginPass(render::RenderGraph::Name(node.pass),
                    node.pass == Pass::Capture || node.pass == Pass::Post ? int(node.index) : -1);
            }
        }
        if (node.begin != Image::Invalid)
        {
            BeginColorScope(node.begin);
        }
        switch (node.pass)
        {
        case Pass::Capture: DrawToRenderTarget(mSceneCaptureQueue[node.index]); break;
        case Pass::Queue:
            mSceneCaptureQueue.clear();
            BuildFrameQueue();
            break;
        case Pass::Shadow:
        {
            const auto before = GetDrawCallCount();
            DrawShadowPass();
            mRenderStats.shadowDrawCallCount = GetDrawCallCount() - before;
            break;
        }
        case Pass::Restore: RestoreAfterShadowPass(); break;
        case Pass::Background: DrawBackgroundPass(); break;
        case Pass::Sky: DrawSkyPass(); break;
        case Pass::World: DrawWorldPass(); break;
        case Pass::OverlayScreen: DrawOverlayScreenPass(); break;
        case Pass::Post:
            DrawPostEffectPass(mGraph->Stage(node.index), node.input, node.begin);
            break;
        case Pass::UI: DrawUIPass(); break;
        case Pass::Fade: DrawFadePass(); break;
        case Pass::Overlay: overlay->Submit(); break;
        case Pass::Present:
            if (mProfiler)
            {
                mProfiler->Finish();
            }
            EndFrame();
            break;
        }
        if (node.end != Image::Invalid)
        {
            EndColorScope(node.end);
        }
        if (timed && (!grouped || node.end != Image::Invalid ||
                      node.pass == Pass::Capture || node.pass == Pass::Shadow))
        {
            mProfiler->EndPass();
            timed = false;
        }
    }
}

//==============================================================================
// キャプチャ中はメインカメラ基準のシャドウマップに対応するライト行列を維持する。
//==============================================================================
void IRenderer::StoreSpotShadows(int* flags, float* vp0, float* vp1) const
{
    // キャプチャはメインカメラとライトの選別順が異なる。
    if (!mEnableShadow || mIsDrawingCapture)
    {
        return;
    }
    static_assert(kSpotShadowCount == 2);
    flags[1] = mSpotShadowLights[0];
    flags[2] = mSpotShadowLights[1];
    std::memcpy(vp0, mSpotShadowVP[0].GetAsFloatPtr(), sizeof(float) * 16);
    std::memcpy(vp1, mSpotShadowVP[1].GetAsFloatPtr(), sizeof(float) * 16);
}

void IRenderer::BuildFrameQueue(const Actor* hidden)
{
    const Matrix4 vp = GetViewMatrix() * GetProjectionMatrix();
    mViewLights = mLightingManager ? mLightingManager->BuildLightData(mViewMatrix) : SceneLightData{};
    if (!mIsDrawingCapture)
    {
        UpdateShadowLightMatrices();
        mSpotShadowLights.fill(0);
        mActiveShadowMaps = kShadowCascadeCount;
        if (mEnableShadow)
        {
            mActiveShadowMaps += BuildSpotShadows(mViewLights, mSpotShadowLights, mSpotShadowVP);
        }
    }

    std::array<Matrix4, kShadowMapCount> lightMatrices;
    const int count = mEnableShadow && !mIsDrawingCapture ? mActiveShadowMaps : 0;
    for (int c = 0; c < count; ++c)
    {
        lightMatrices[c] = GetLightSpaceMatrix(c);
    }

    FrameQueueBuilder builder{mFrameQueue, [this](const PipelineHandle& pipeline) {
        return GetPipelineSortKey(pipeline);
    }};
    builder.Build(mVisualComps, vp, std::span(lightMatrices).first(count), hidden);
    mRenderStats.RecordQueue(mIsDrawingCapture, static_cast<unsigned int>(mFrameQueue.queue.Items().size()));
}

IRenderer::SceneCaptureScope::SceneCaptureScope(IRenderer& renderer, const SceneCaptureRequest& request)
    : mRenderer(renderer)
    , mPreviousCapture(renderer.mIsDrawingCapture)
{
    mRenderer.PushCameraState();
    mSavedFrame = std::move(mRenderer.mFrameQueue);
    mRenderer.mIsDrawingCapture = true;

    // 従来どおりキャプチャの VP は view と proj から計算し、メインのキャッシュは維持する。
    mRenderer.mViewMatrix = request.view;
    mRenderer.mProjectionMatrix = request.proj;
    mRenderer.mInvView = request.view;
    mRenderer.mInvView.Invert();
}

IRenderer::SceneCaptureScope::~SceneCaptureScope()
{
    mRenderer.PopCameraState();
    mRenderer.mFrameQueue = std::move(mSavedFrame);
    mRenderer.mIsDrawingCapture = mPreviousCapture;
}

void IRenderer::DrawCaptureItems(const SceneCaptureRequest& request)
{
    render::ForEachCaptureItem(mFrameQueue, request, [this](const RenderItem& item) {
        DrawItem(item, RenderPass::World, -1);
    });
}

} // namespace toy
