//======================================================================
// VKRenderer
//  Vulkan のフレーム進行と描画リソースを管理する。
//  ・set 0 はワールドと UI で分け、描画パスに合わせて切り替える。
//  ・set 1 はベースマップを描画直前に Push する。
//  ・set 2 は同一フレーム内で同じボーンパレットの描画に再利用する。
//  ・set 3 はライト視点で生成したシャドウマップの参照に使う。
//======================================================================
#pragma once
#include <unordered_map>

#include "Render/IRenderer.h"
#include "Render/VK/VKComputeQueue.h"
#include "Render/VK/VKDeviceContext.h"
#include "Render/VK/VKSwapchain.h"
#include "Render/VK/VKFrameContext.h"
#include "Render/VK/Pipeline/VKPipelineLibrary.h"
#include "Render/VK/VKUniformSet.h"
#include "Render/VK/VKSceneCaptureResources.h"
#include "Render/VK/VKShadowResources.h"
#include "Render/VK/VKPostEffectResources.h"
#include "Utils/MathUtil.h"

#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace toy
{

class Application;
class Texture;
class VKComputePipeline;
struct VKResolvedPipeline;

//======================================================================
// VKRenderer
//======================================================================
class VKRenderer : public IRenderer
{
public:
    static constexpr uint32_t ApiVersion = VKDeviceContext::ApiVersion;

    //==========================================================
    // ライフサイクル（IRenderer）
    //==========================================================
    VKRenderer();
    virtual ~VKRenderer();

    bool Initialize(const Application* app) override;
    void Shutdown() override;

    // 追加描画用の借用ハンドル。デバイスと画面用パスは Renderer が所有する。
    struct OverlayDevice
    {
        VkInstance instance;
        VkPhysicalDevice physicalDevice;
        VkDevice device;
        uint32_t queueFamily;
        VkQueue queue;
        uint32_t imageCount;
        uint32_t framesInFlight;
        VkFormat colorFormat;
        VkFormat depthFormat;
        uint64_t generation;
    };
    struct OverlayFrame
    {
        VkCommandBuffer commands;
        VkFormat colorFormat;
        VkFormat depthFormat;
        uint64_t generation;
    };
    OverlayDevice GetOverlayDevice() const;
    // Submit 中だけ有効。画面に描画できない場合は commands が VK_NULL_HANDLE。
    OverlayFrame GetOverlayFrame() const;

    void WaitIdle() override;
    void SampleCounter(VkCommandBuffer cmd, VkBuffer source, VkDeviceSize offset,
                       std::weak_ptr<uint32_t> result);

    std::shared_ptr<IRenderTarget> CreateRenderTarget() override;

    void OnWindowResized(int pixelW, int pixelH) override;

    void SetVSync(bool enable) override;

    void BeginResourceUpdates() override;
    void EndResourceUpdates() override;
    bool BeginFrame() override;
    void EndFrame() override;
    void KeepGeometryForFrame(const std::shared_ptr<VertexArray>& geometry) override
    {
        mFrame.KeepGeometry(geometry);
    }

    //==========================================================
    // 描画フェーズ（IRenderer）
    //  - 画面描画 は World/UI を同一pass内で描く前提
    //==========================================================
    Matrix4 GetLightSpaceMatrix(int cascadeIndex) const override;

    void DrawShadowPass() override;
    void RestoreAfterShadowPass() override;
    void DrawBackgroundPass() override;
    void DrawSkyPass() override;
    void DrawWorldPass() override;
    void DrawOverlayScreenPass() override;
    void DrawFadePass() override;
    void BeginColorScope(render::Image) override;
    void DrawPostEffectPass(const PostEffectStage&, render::Image, render::Image) override;
    void DrawUIPass() override;

    // “描画1単位”
    void DrawItem(const RenderItem& it, RenderPass pass, int cascadeIndex) override;

private:
    // DrawItem タイプ別分割（private helpers）
    void DrawItem_Shadow(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet, VKResolvedPipeline pipeline);
    void DrawItem_Sprite(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet, VKResolvedPipeline pipeline);
    void DrawItem_Mesh(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet, VKResolvedPipeline pipeline);
    void DrawItem_SkinnedMesh(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                              VKResolvedPipeline pipeline);
    void DrawItem_UnlitQuad(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                            VKResolvedPipeline pipeline);
    void DrawItem_Ocean(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                        VKResolvedPipeline pipeline);
    void DrawItem_SkyDome(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                          VKResolvedPipeline pipeline);
    void DrawItem_Overlay(VkCommandBuffer cmd, const RenderItem& it, VKResolvedPipeline pipeline);
    void DrawItem_Debug(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet, VKResolvedPipeline pipeline);
    void DrawItem_Surface(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                          VKResolvedPipeline pipeline);
    void DrawItem_PointCloud(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                             VKResolvedPipeline pipeline);
    void DrawItem_Particle(VkCommandBuffer cmd, const RenderItem& it, VkDescriptorSet sceneSet,
                           VKResolvedPipeline pipeline);

public:
    // bucket draw（VKRenderer専用補助）
    void DrawBucket_UI(const std::vector<uint32_t>& bucket);
    void DrawBucket_Sky(const std::vector<uint32_t>& bucket);
    void DrawBucket_OverlayScreen(const std::vector<uint32_t>& bucket);

    PipelineHandle GetDrawPipeline(const RenderItem& item, const std::string& glProgram = {}) override;
    PipelineHandle GetPipelineHandle(const std::string& name) override;
    uint64_t GetPipelineSortKey(const PipelineHandle& h) const override;

    const VkDevice GetVKDevice() const
    {
        return mContext.Device();
    }
    const VkPhysicalDevice GetVKPhysicalDevice() const
    {
        return mContext.PhysicalDevice();
    }

public:
    //==========================================================
    // Descriptor / UBO（set=0/1/2/3 の管理）
    //==========================================================
    bool CreateDescriptorPool();
    void DestroyDescriptorPool();

    // SceneUBO + SceneSet(set=0) は World/UI 両方作る
    bool CreateSceneUBO();
    void DestroySceneUBO();

    // ワールド用と UI 用の定数を互いに上書きしないよう、更新先を明示する。
    void UpdateSceneUBO_World();                       // mSceneUniformWorld
    void UpdateSceneUBO_UI(const Matrix4& uiViewProj); // mSceneUniformUI

    VkCommandBuffer GetCurrentCommandBuffer() const
    {
        return mFrame.Commands();
    }

private:
    //==========================================================
    // Vulkan 初期化（大枠）
    //==========================================================
    bool CreateScreen();

    // cmd / sync

    // swapchain recreate
    bool RecreateSwapchain();

    // pipelines
    bool BuildDefaultPipelines();

private:
    //==========================================================
    // コマンド（one-time cmd）
    //==========================================================
    VkCommandBuffer BeginOneTimeCommands();
    bool EndOneTimeCommands(VkCommandBuffer cmd);

private:
    //==========================================================
    // バッファ（host-visible）
    //==========================================================
    bool CreateBufferHostVisible(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer& outBuf, VkDeviceMemory& outMem);


private:
    //==========================================================
    // Color rendering 制御
    //  - World と UI を 同じ描画区間 で描くための補助
    //==========================================================
    void EndColorScope(render::Image) override;

private:
    //==========================================================
    // 主要ハンドル
    //==========================================================
    SDL_Window* mWindow { nullptr };

    VKDeviceContext mContext;

    VKSwapchain mScreen{mContext};

    VKFrameContext mFrame{mContext, mScreen};
    bool mNeedRecreateSwapchain { false };
    uint64_t mSwapchainGeneration { 0 };

    // vkQueueSubmit/vkWaitForFences等が致命的に失敗した場合に立てる。
    //   一度立ったら以降のBeginFrame()は即falseを返し、
    //   signalされないfenceをUINT64_MAXで待ち続けて無限フリーズするのを防ぐ。
    bool mDeviceLost         { false };

    float mWindowDisplayScale { 1.0f };

    // 描画中のカラー画像。描画区間外では VK_NULL_HANDLE。
    VkImage mActiveColorImage { VK_NULL_HANDLE };

private:
    //==========================================================
    // Pipeline
    //==========================================================
    VKPipelineLibrary mPipelines;
    VkPipeline mBoundPipeline {};
    std::array<VkDescriptorSet, 4> mBoundSets {};
    std::array<VkBuffer, 2> mBoundVertices {};
    VkBuffer mBoundIndex {};
    VkIndexType mBoundIndexType {};
    bool BindVertexArrayVK(VkCommandBuffer cmd, const GeometryHandle& gh);
    void BindVertices(VkCommandBuffer cmd, VkBuffer vertex, VkBuffer instance = VK_NULL_HANDLE);
    void BindIndex(VkCommandBuffer cmd, VkBuffer buffer, VkIndexType type);
    void BindPipeline(VkCommandBuffer cmd, const VKPipeline* pipe);
    void BindSets(VkCommandBuffer cmd, VkPipelineLayout layout, uint32_t first, uint32_t count,
                  const VkDescriptorSet* sets);

private:
    //==========================================================
    // DescriptorPool / SceneUBO / SceneSet（set=0）
    //  - mDescPool は UBO 系（Scene set=0 / Skinned set=2 / Sky / Overlay）用
    //==========================================================
    VkDescriptorPool mDescPool { VK_NULL_HANDLE };

    // SceneUBO + SceneSet（per frame, set=0）: World / UI
    VKUniformSet mSceneUniformWorld;
    VKUniformSet mSceneUniformUI;

private:
    //==========================================================
    // BaseMap(set=1) + fallback(1x1 white)
    //==========================================================
    VkImage mFallbackWhiteImg {};
    VkDeviceMemory mFallbackWhiteMem {};
    VkImageView mFallbackWhiteView {};
    VkSampler mFallbackWhiteSampler {};
    bool CreateFallbackWhiteTexture();
    void DestroyFallbackWhiteTexture();
    bool PushBaseMap(VkCommandBuffer cmd, VkPipelineLayout layout, const Texture* texture) const;
    bool BindTextured(VkCommandBuffer cmd, VKResolvedPipeline pipeline, VkDescriptorSet scene, const Texture* texture,
                      VkDescriptorSet shadow = VK_NULL_HANDLE, VkDescriptorSet palette = VK_NULL_HANDLE);

private:
    //==========================================================
    // Skinned palette slot pool（set=2）
    //  - draw ごとに UBO/DS を切る（同一cmd内の上書き事故を避ける）
    //==========================================================
    struct SkinnedPaletteSlot
    {
        void* mapped {};
        std::vector<Matrix4> snapshot;
        VkBuffer ubo        { VK_NULL_HANDLE };
        VkDeviceMemory mem  { VK_NULL_HANDLE };
        VkDescriptorSet set { VK_NULL_HANDLE }; // set=2（mDescPool）
        uint32_t capacity   { 0 };                // 確保済みのボーン数（このバッファが保持できる上限）
    };

    // シェーダ側 (VK/src/SkinnedMesh.vert, Shadow_SkinnedMesh.vert) は
    // runtime-sized array（SSBO, mat4 matrixPalette[];）なのでコンパイル時の上限は無い。
    // バッファは AcquireSkinnedSet() 内で必要なボーン数ぶんだけ確保/成長させる。
    // これは設計上の上限ではなく、壊れたデータによる暴走確保を防ぐための安全弁。
    static constexpr uint32_t kPaletteSanityCap { 8192 };

    std::vector<std::vector<SkinnedPaletteSlot>> mSkinnedSlots;
    std::vector<uint32_t> mSkinnedSlotCursor;
    std::unordered_map<const Matrix4*, uint32_t> mPaletteSlots;

    VkDescriptorSet AcquireSkinnedSet(const Matrix4* palette, uint32_t paletteCount, VKResolvedPipeline pipeline);

    void DestroySkinnedSlots();

public:
    //==========================================================
    // Compute resources stay alive until all in-flight frames have completed.
    using ComputeBuffer = VKRetiredBuffer;
    void RetireComputeResources(std::unique_ptr<VKComputePipeline> pipeline,
                                std::vector<ComputeBuffer> buffers);

    void FinishComputeForReadback();
    VKComputeQueue& ComputeQueue() { return mComputeQueue; }

private:
    VKComputeQueue mComputeQueue;

    //==========================================================
    // Shadow mapping（Vulkan）
    //==========================================================
    bool CreateShadowResources();
    void UpdateShadowLightMatrices() override;
    void UpdateShadowSceneUBO(int cascadeIndex);

    bool BuildShadowPipelinesOnly();

    VKShadowResources mShadow{mContext};
    std::array<Matrix4, kShadowCascadeCount> mLightVP{Matrix4::Identity, Matrix4::Identity};

private:
    //==========================================================
    // SkyDome (set=1 UBO)
    //==========================================================
    bool CreateSkyUBO();
    void DestroySkyUBO();
    void UpdateSkyUBO(const SkyDomePayload& sky, const Matrix4& world);

    VKUniformSet mSkyUniform;

private:
    //==========================================================
    // OverlayScreen / WeatherOverlay (set=1 UBO)
    //==========================================================
    bool CreateOverlayUBO();
    void DestroyOverlayUBO();
    void UpdateOverlayUBO(const OverlayPayload& overlay);

    VKUniformSet mOverlayUniform;

private:
    //==========================================================
    // SceneCapture
    //  - mIsDrawingCapture は IRenderer 側で共有定義（BuildFrameQueue が参照するため）
    //==========================================================
    VKSceneCaptureResources mCapture;
    void UpdateSceneUBO_Capture(const Matrix4& viewProj);
    bool AcceptCapture(const SceneCaptureRequest&, size_t) const override;
    void DrawToRenderTarget(const SceneCaptureRequest& req) override;

private:
    VKPostEffectResources mPostResources;
};

} // namespace toy
