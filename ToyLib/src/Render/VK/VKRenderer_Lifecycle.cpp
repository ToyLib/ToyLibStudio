//======================================================================
// Render/VK/VKRenderer_Lifecycle.cpp
//  レンダラーの初期化と終了、画面サイズや垂直同期の変更を扱う。
//  使用中のテクスチャや粒子用リソースは、GPU の参照が終わるまで解放を遅らせる。
//======================================================================
#include "Utils/Log.h"
#include "Render/VK/VKRenderer.h"
#include "VKGpuProfiler.h"
#include "Pipeline/VKMeshPipelineNames.h"

#include "Engine/Core/Application.h"
#include "Render/RenderBackendState.h"
#include "Render/VK/Pipeline/VKComputePipeline.h"
#include "Render/VK/Pipeline/VKPipelinePresets.h"
#include "Render/VK/VKSceneRenderTarget.h"
#include "Render/VK/VKUtil.h"

#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <set>
#include <vector>

namespace toy
{

//--------------------------------------------------------------
// ctor/dtor
//--------------------------------------------------------------
VKRenderer::VKRenderer() : IRenderer()
{
}

VKRenderer::~VKRenderer()
{
    Shutdown();
}

//--------------------------------------------------------------
// Initialize
//--------------------------------------------------------------
bool VKRenderer::Initialize(const Application* app)
{
    if (!app)
    {
        toy::LogError("[VKRenderer] Initialize failed: app is null");
        return false;
    }

    mDeviceLost = false;
    mWindow = app->GetSDLWindow();
    if (!mWindow)
    {
        toy::LogError("[VKRenderer] Initialize failed: SDL window is null");
        return false;
    }

    int pixelW = 0;
    int pixelH = 0;
    SDL_GetWindowSizeInPixels(mWindow, &pixelW, &pixelH);
    mScreenWidth = static_cast<float>(pixelW);
    mScreenHeight = static_cast<float>(pixelH);

    mWindowDisplayScale = SDL_GetWindowDisplayScale(mWindow);
    if (mWindowDisplayScale <= 0.0f)
    {
        mWindowDisplayScale = 1.0f;
    }

    if (!mContext.Initialize(mWindow, mEnableValidation, mEnableGpuAssistedValidation))
    {
        return false;
    }
    mDeviceName = mContext.DeviceName();

    if (!CreateScreen())
    {
        Shutdown();
        return false;
    }
    if (!mFrame.Initialize())
    {
        Shutdown();
        return false;
    }

    mProfiler = std::make_unique<VKGpuProfiler>(mContext, mFrame);

    // common geometry (既存経路)
    CreateSpriteVerts();
    CreateFullScreenQuad();
    CreateSurfaceQuad();

    //==========================================================
    // Pipeline (Format/Extent に依存するので先に作る)
    //==========================================================
    if (!BuildDefaultPipelines())
    {
        Shutdown();
        return false;
    }

    // Default view/proj
    mViewMatrix = Matrix4::CreateLookAt(Vector3(0, 0.5f, -3), Vector3(0, 0, 10), Vector3::UnitY);
    mProjectionMatrix =
        Matrix4::CreatePerspectiveFOV(Math::ToRadians(mPerspectiveFOV), mScreenWidth, mScreenHeight, 1.0f, 2000.0f);

    //==========================================================
    // Descriptors
    //  - set=0 : Scene UBO (World/UI)
    //  - set=1 : Texture (BaseMap)
    //  - set=2 : Skinned palette UBO (slot pool)
    //==========================================================
    if (!CreateDescriptorPool())
    {
        Shutdown();
        return false;
    }
    if (!CreateSceneUBO())
    {
        Shutdown();
        return false;
    }
    auto* mesh = mPipelines.Get(vkmesh::Mesh);
    if (!mesh || !mesh->IsValid() ||
        !mCapture.Create(mContext, mDescPool, mesh->GetSetLayout(0), mFrame.Count()))
    {
        Shutdown();
        return false;
    }
    if (!CreateOverlayUBO())
    {
        Shutdown();
        return false;
    }
    if (!CreateFallbackWhiteTexture())
    {
        Shutdown();
        return false;
    }
    if (!CreateSkyUBO())
    {
        Shutdown();
        return false;
    }

    // Shadow
    // BuildDefaultPipelines() はこれより前に呼ばれており、その時点では
    //   シャドウ用の深度形式がまだ無いため ShadowMesh/ShadowSkinned は作られない。
    //   CreateShadowResources() で深度形式を決定した後、ここで改めて
    //   シャドウ用パイプラインだけを作る（さもないと初回起動時は影が一切出ない）。
    if (!CreateShadowResources() || !BuildShadowPipelinesOnly())
    {
        Shutdown();
        return false;
    }

    ++mSwapchainGeneration;
    toy::Log("[VKRenderer] Init OK. Swapchain(%ux%u) Scale=%g Images=%u",
             mScreen.Extent().width, mScreen.Extent().height, mWindowDisplayScale, mScreen.ImageCount());
    return true;
}

//--------------------------------------------------------------
// Shutdown
//--------------------------------------------------------------
void VKRenderer::Shutdown()
{
    if (mContext.Retirement())
    {
        mContext.Uploads().SetAccepting(false);
        mContext.Uploads().DiscardRecording();
        mContext.Retirement()->DiscardRecording();
    }
    WaitIdle();
    // Capture references may own render targets. Drop them after waiting, before destroying the device.
    mSceneCaptureQueue.clear();
    mComputeQueue = {};
    ClearGeometryStreams();

    mShadow.Destroy();
    mPostResources.Destroy();

    //==========================================================
    // Descriptors (must be destroyed before VkDevice)
    //==========================================================
    DestroyOverlayUBO();
    DestroySkyUBO();
    DestroySkinnedSlots();
    mCapture.Destroy();
    DestroySceneUBO();

    DestroyFallbackWhiteTexture();
    DestroyDescriptorPool();

    // IRenderer resources
    mFullScreenQuad.reset();
    mSpriteQuad.reset();
    mSurfaceQuad.reset();

    mPipelines.DestroyAll();

    mProfiler.reset();
    mFrame.Shutdown();
    mScreen.Destroy();

    mContext.Shutdown();
    mWindow = nullptr;
    mNeedRecreateSwapchain = false;

    // skinned slots safety
    mSkinnedSlots.clear();
    mSkinnedSlotCursor.clear();
}

void VKRenderer::WaitIdle()
{
    if (!mContext.WaitIdle())
    {
        mDeviceLost = true;
    }
}

//--------------------------------------------------------------
// CreateRenderTarget
//--------------------------------------------------------------
std::shared_ptr<IRenderTarget> VKRenderer::CreateRenderTarget()
{
    return std::make_shared<VKSceneRenderTarget>(mScreen.ColorFormat());
}

//--------------------------------------------------------------
// OnWindowResized
//--------------------------------------------------------------
void VKRenderer::OnWindowResized(int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        toy::LogDebug("[VKRenderer] OnWindowResized ignored: %dx%d", width, height);
        return;
    }

    mScreenWidth = static_cast<float>(width);
    mScreenHeight = static_cast<float>(height);

    // 起動直後、SDL3がDPI補正等で同じサイズのRESIZEイベントを連続で
    //   発火することがある（実際どのログでも起動直後に2回連続で発生）。
    //   サイズが変わっていないのに毎回スワップチェーンを作り直すと、
    //   一瞬だけ画面が乱れる/暗転するちらつきの原因になり得るため、
    //   実際にサイズが変わった場合のみ再構築する。
    if (mScreen.Extent().width == static_cast<uint32_t>(width) &&
        mScreen.Extent().height == static_cast<uint32_t>(height))
    {
        return;
    }

    mNeedRecreateSwapchain = true;
}

//--------------------------------------------------------------
// SetVSync
//  PresentModeはスワップチェーン作成時に固定されるため、
//  フラグを更新した上でスワップチェーンを作り直す。
//--------------------------------------------------------------
void VKRenderer::SetVSync(bool enable)
{
    if (mVSync == enable)
    {
        return;
    }

    mVSync = enable;
    mNeedRecreateSwapchain = true;
}

//--------------------------------------------------------------
// Compute resources: deferred destroy
//--------------------------------------------------------------
void VKRenderer::RetireComputeResources(std::unique_ptr<VKComputePipeline> pipeline,
                                        std::vector<ComputeBuffer> buffers)
{
    mContext.Retirement()->RetireCompute(std::move(pipeline), std::move(buffers));
}

} // namespace toy
