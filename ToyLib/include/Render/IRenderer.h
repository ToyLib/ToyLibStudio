#pragma once

//==============================================================================
// IRenderer
//  OpenGL と Vulkan で共有する描画処理のインターフェース。
//  BuildFrameQueue() で視点ごとに描画項目を集め、描画パス別のグループに振り分ける。
//==============================================================================

// Engine / Utils
#include "Utils/MathUtil.h"

// Render
#include "Render/GeometryStreamPool.h"
#include "Render/PostEffect.h"
#include "Render/FrameQueue.h"
#include "Render/LightingManager.h"
#include "Render/RenderStats.h"
#include "Render/GpuProfile.h"
#include "Render/SceneCaptureRequest.h"
#include "Render/UIScaleInfo.h"
#include "Render/VisualLayer.h"


// SDL
#include <SDL3/SDL.h>

// Std
#include <algorithm>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace toy
{
namespace render { class RenderGraph; enum class Image; }

//==============================================================================
// ScreenProjectResult
//  - WorldToScreen() の結果
//==============================================================================
struct ScreenProjectResult
{
    bool    visible;        // 画面内に投影されているか
    Vector2 screen;         // スクリーン座標（0〜width / 0〜height）
    Vector2 virtualScreen;  // 仮想スクリーン座標
    float   depth;          // 深度（0〜1）
};

//==============================================================================
// Renderer
//==============================================================================
class IRenderer
{
public:
    IRenderer();
    virtual ~IRenderer();
    
    const std::string GetDeviceName() const { return mDeviceName; }

    //--------------------------------------------------------------------------
    // Initialize / Shutdown
    //--------------------------------------------------------------------------

    virtual bool Initialize(const class Application* app) { return false; }
    virtual void Shutdown() {};
    virtual void WaitIdle() {};
    virtual void BeginResourceUpdates() {}
    virtual void EndResourceUpdates() {}
    // 動的に差し替える頂点配列を GPU の読み取り完了まで保持する。
    virtual void KeepGeometryForFrame(const std::shared_ptr<class VertexArray>&) {}

    //--------------------------------------------------------------------------
    // Main draw
    //--------------------------------------------------------------------------

    void Draw(class IRenderOverlay* overlay = nullptr);

    // 即時描画。通常は RequestSceneCapture() でフレーム開始時の描画を予約する。
    virtual void DrawToRenderTarget(const struct SceneCaptureRequest& req) {};

    //--------------------------------------------------------------------------
    // Clear / Debug
    //--------------------------------------------------------------------------

    virtual void SetClearColor(const Vector3& color);
    const Vector3& GetClearColor() const { return mClearColor; }

    void SetWireColor(const Vector3& color) { mWireColor = color; }
    const Vector3& GetWireColor() const { return mWireColor; }
    const Vector3& GetOBBColor() const { return mOBBColor; }
    // F4で表示するコライダーのうち、攻撃判定（C_HITBOX）の色。
    const Vector3& GetAttackColliderColor() const { return mAttackColliderColor; }

    // フレーム統計（メイン描画とキャプチャを分けて集計）
    void AddDrawCall() { mRenderStats.AddDrawCall(mIsDrawingCapture); }
    void SetGpuProfileMode(GpuProfileMode mode)
    {
        if (mProfiler)
        {
            mProfiler->SetMode(mode);
        }
    }
    const GpuProfile& GetGpuProfile() const
    {
        static const GpuProfile unsupported{};
        return mProfiler ? mProfiler->Profile() : unsupported;
    }
    const RenderStats& GetRenderStats() const { return mRenderStats; }
    unsigned int GetDrawCallCount() const { return mRenderStats.main.drawCallCount; }
    unsigned int GetRTTDrawCallCount() const { return mRenderStats.capture.drawCallCount; }

    // バックエンドが計測したフレーム待ち時間（ms）。GL のバッファ交換や Vulkan の同期・提示を含む。
    // Application は描画処理の経過時間からこの値を引く。GPU 自体の実行時間は GPU 計測で確認する。
    float GetFrameWaitTimeMs() const { return mFrameWaitTimeMs; }
    
    //--------------------------------------------------------------------------
    // Vsync
    //--------------------------------------------------------------------------
    virtual void SetVSync(bool enable) { mVSync = enable; }
    bool IsVSyncEnabled() const { return mVSync; }

    //--------------------------------------------------------------------------
    // Camera / View
    //--------------------------------------------------------------------------

    void SetViewMatrix(const Matrix4& view)
    {
        mViewMatrix = view;
        mInvView    = view;
        mInvView.Invert();
        mViewProjMatrix = mViewMatrix * mProjectionMatrix;
    }

    Matrix4 GetViewMatrix() const { return mViewMatrix; }
    Matrix4 GetInvViewMatrix() const { return mInvView; }

    Matrix4 GetProjectionMatrix() const { return mProjectionMatrix; }

    void SetProjectionMatrix(const Matrix4& mat)
    {
        mProjectionMatrix = mat;
        mViewProjMatrix   = mViewMatrix * mProjectionMatrix;
    }

    Matrix4 GetViewProjMatrix() const { return mViewProjMatrix; }

    float GetPerspectiveFov() const { return mPerspectiveFOV; }
    void SetPerspectiveFov(float f) { mPerspectiveFOV = f; }

    Vector3 GetCameraPosition() const
    {
        return mInvView.GetTranslation();
    }
    

    //--------------------------------------------------------------------------
    // Screen / UI
    //--------------------------------------------------------------------------

    float GetScreenWidth()  const { return mScreenWidth; }
    float GetScreenHeight() const { return mScreenHeight; }

    float GetVirtualWidth()  const { return mVirtualWidth; }
    float GetVirtualHeight() const { return mVirtualHeight; }

    void SetVirtualResolution(float w, float h);
    UIScaleInfo GetUIScaleInfo() const;
    UIScaleInfo GetUIScaleInfo(float virtualWidth, float virtualHeight) const;

    float GetWindowDisplayScale() const { return mWindowDisplayScale; }
    virtual void OnWindowResized(int pixelW, int pixelH) {};

    //--------------------------------------------------------------------------
    // Scene capture request
    //--------------------------------------------------------------------------

    virtual std::shared_ptr<class IRenderTarget>  CreateRenderTarget() { return nullptr; }
    void RequestSceneCapture(const SceneCaptureRequest& req);

    //--------------------------------------------------------------------------
    // VisualComponent management
    //--------------------------------------------------------------------------

    // 診断用。コンポーネントの追加・削除をまたいで保持しない。
    std::span<class VisualComponent* const> VisualComponents() const { return mVisualComps; }
    void AddVisualComp(class VisualComponent* comp);
    void RemoveVisualComp(class VisualComponent* comp);

    //--------------------------------------------------------------------------
    // Resources / helpers
    //--------------------------------------------------------------------------

    virtual void UnloadData() {};
    const std::string GetShaderPath() const { return mShaderPath; }

    std::shared_ptr<class LightingManager> GetLightingManager() const
    {
        return mLightingManager;
    }

    //--------------------------------------------------------------------------
    // Shadow mapping (CSM)
    //--------------------------------------------------------------------------

    // 各バックエンドがカスケードごとのライト VP を返す。
    virtual Matrix4 GetLightSpaceMatrix(int /*cascadeIndex*/) const
    {
        return Matrix4::Identity;
    }

    // GL 固有リソース → GLRenderer でオーバーライド。VK は nullptr を返す。
    virtual std::shared_ptr<class Texture> GetShadowMapTexture(int /*cascadeIndex*/) const
    {
        return nullptr;
    }

    float GetCascadeSplit0() const { return mCascadeSplit0; }
    void SetCascadeSplit0(float f) { mCascadeSplit0 = f; }

    float GetCascadeBlend() const { return mCascadeBlend; }
    void SetCascadeBlend(float f) { mCascadeBlend = f; }
    
    float GetShadowBias() const { return mShadowBias; }
    void SetShadowBias(float f) { mShadowBias = f; }
    
    bool IsShadowEnabled() const { return mEnableShadow; }
    void SetShadowEnabled(bool enabled) { mEnableShadow = enabled; }

    //--------------------------------------------------------------------------
    // Common geometry
    //--------------------------------------------------------------------------

    // 戻り値は現在のフレーム内で有効。所有権はレンダラーにある。
    VertexArray* UploadPointCloud(std::span<const float> instances)
    {
        return mGeometryStreams.UploadPoints(instances);
    }

    VertexArray* UploadPolyline(std::span<const Vector3> points, bool closed)
    {
        return mGeometryStreams.Upload(points, closed);
    }

    std::shared_ptr<class VertexArray> GetSpriteQuad() const
    {
        return mSpriteQuad;
    }

    std::shared_ptr<class VertexArray> GetFullScreenQuad() const
    {
        return mFullScreenQuad;
    }

    std::shared_ptr<class VertexArray> GetSurfaceQuad() const
    {
        return mSurfaceQuad;
    }

    //--------------------------------------------------------------------------
    // Text / 2D helper
    //--------------------------------------------------------------------------

    std::shared_ptr<class Texture> CreateTextTexture(
        const std::string& text,
        const Vector3& color,
        std::shared_ptr<class TextFont> font);

    ScreenProjectResult WorldToScreen(const Vector3& worldPos) const;

    //--------------------------------------------------------------------------
    // Post effect
    //--------------------------------------------------------------------------

    void SetPostEffect(const PostEffectDesc& desc) { mPost = desc; }
    const PostEffectDesc& GetPostEffect() const { return mPost; }

    //--------------------------------------------------------------------------
    // Fade
    //--------------------------------------------------------------------------

    void SetFade(float alpha, const Vector3& color = Vector3(0,0,0))
    {
        mFadeAlpha  = std::clamp(alpha, 0.0f, 1.0f);
        mFadeColor  = color;
        mEnableFade = (mFadeAlpha > 0.0f);
    }

    //--------------------------------------------------------------------------
    // Handle conversion
    //--------------------------------------------------------------------------

    GeometryHandle GetSpriteQuadHandle() const;
    GeometryHandle GetSurfaceQuadHandle() const;

    // 描画状態の確定後に呼ぶ。GL のメッシュと VK は item から選択し、その他の GL 描画は glProgram を使う。
    virtual PipelineHandle GetDrawPipeline(const RenderItem& item, const std::string& glProgram = {});
    virtual PipelineHandle GetPipelineHandle(const std::string& name) = 0;
    TextureHandle  ToHandle(const std::shared_ptr<Texture>& tex) const;
    MaterialHandle ToHandle(const std::shared_ptr<Material>& mat) const;

    // 現在の FrameQueue に格納された描画用ペイロード
    const SpritePayload& GetSpritePayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetSpritePayload(idx);
    }
    const UnlitQuadPayload& GetUnlitQuadPayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetUnlitQuadPayload(idx);
    }
    const DebugPayload& GetDebugPayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetDebugPayload(idx);
    }
    const SurfacePayload& GetSurfacePayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetSurfacePayload(idx);
    }
    const ParticlePayload& GetParticlePayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetParticlePayload(idx);
    }
    const OverlayPayload& GetOverlayPayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetOverlayPayload(idx);
    }
    const OceanPayload& GetOceanPayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetOceanPayload(idx);
    }
    const SkyDomePayload& GetSkyDomePayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetSkyDomePayload(idx);
    }
    const SkinnedMeshPayload& GetSkinnedMeshPayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetSkinnedMeshPayload(idx);
    }
    const MeshPayload& GetMeshPayload(uint32_t idx) const
    {
        return mFrameQueue.queue.GetMeshPayload(idx);
    }

    
protected:
    SDL_Window*   mWindow             { nullptr };
    
    std::string mDeviceName;

    //--------------------------------------------------------------------------
    //--------------------------------------------------------------------------


    float         mWindowDisplayScale { 1.0f };

    //--------------------------------------------------------------------------
    // Screen / Camera
    //--------------------------------------------------------------------------

    float   mScreenWidth   {};
    float   mScreenHeight  {};
    float   mVirtualWidth  {};
    float   mVirtualHeight {};

    float   mPerspectiveFOV { 45.0f };

    Matrix4 mViewMatrix       {};
    Matrix4 mInvView          {};
    Matrix4 mProjectionMatrix {};
    Matrix4 mViewProjMatrix   {};
    
    bool mVSync         { true };

    //--------------------------------------------------------------------------
    // Debug / Colors
    //--------------------------------------------------------------------------

    Vector3 mClearColor { Vector3(0.2f, 0.5f, 0.8f) };
    Vector3 mWireColor  { Vector3(1.0f, 1.0f, 1.0f) };
    Vector3 mOBBColor   { Vector3(1.0f, 1.0f, 1.0f) };
    // C_HITBOX のデバッグ表示色。描画設定の attackColliderColor で上書きできる。
    Vector3 mAttackColliderColor { Vector3(1.0f, 112.0f / 255.0f, 86.0f / 255.0f) };

    RenderStats mRenderStats {};
    float mFrameWaitTimeMs { 0.0f };

    //--------------------------------------------------------------------------
    // Scene capture queue
    //--------------------------------------------------------------------------

    std::unique_ptr<GpuProfiler> mProfiler;
    std::unique_ptr<render::RenderGraph> mGraph;
    virtual bool AcceptCapture(const SceneCaptureRequest&, size_t) const { return true; }
    std::vector<SceneCaptureRequest> mSceneCaptureQueue {};

    // DrawToRenderTarget() 実行中(true)かどうか。
    // BuildFrameQueue() 側で、SceneCapture 用の一時カメラ切り替え中は
    // シャドウのライトVPを再計算しない、といった分岐に使う。
    bool mIsDrawingCapture { false };

    // GPU の描画先・UBO は各バックエンドが管理する。
    class SceneCaptureScope
    {
    public:
        SceneCaptureScope(IRenderer& renderer, const SceneCaptureRequest& request);
        ~SceneCaptureScope();
        SceneCaptureScope(const SceneCaptureScope&) = delete;
        SceneCaptureScope& operator=(const SceneCaptureScope&) = delete;

    private:
        IRenderer& mRenderer;
        bool mPreviousCapture;
        FrameQueue mSavedFrame;
    };

    void DrawCaptureItems(const SceneCaptureRequest& request);

    //--------------------------------------------------------------------------
    // Lighting / Shadow
    //--------------------------------------------------------------------------

    std::shared_ptr<class LightingManager> mLightingManager;

    float mShadowNear        { 10.0f };
    float mShadowFar         { 100.0f };
    float mShadowOrthoWidth  { 100.0f };
    float mShadowOrthoHeight { 100.0f };
    float mShadowBias        { 0.0015f };

    int   mShadowFBOWidth    { 4096 };
    int   mShadowFBOHeight   { 4096 };

    static constexpr int kShadowCascadeCount { kShadowCascadeCountMax };

    SceneLightData mViewLights{}; // 影と照明が同じ選別結果を参照する。
    // 平行光の 2 枚に続けて、選択されたスポットだけを描画する。
    int mActiveShadowMaps { kShadowCascadeCount };
    std::array<int, kSpotShadowCount> mSpotShadowLights{}; // SceneUBO のライト番号 + 1。0 は未使用。
    std::array<Matrix4, kSpotShadowCount> mSpotShadowVP{};
    void StoreSpotShadows(int* flags, float* vp0, float* vp1) const;

    // mShadowFBO / mShadowMapTexture / mLightSpaceMatrix は GL 固有リソース → GLRenderer.h の private へ移動済み

    float mCascadeSplit0 { 25.0f };
    float mCascadeBlend  { 6.0f };
    
    bool mEnableShadow { true };

    //--------------------------------------------------------------------------
    // Validation (VK限定。GLは無視してよい)
    //  - Renderer_Settings.jsonの"validation"で設定可能（Debugビルドのみ有効。
    //    Releaseビルドでは常に無効）
    //--------------------------------------------------------------------------
    bool mEnableValidation { true };
    bool mEnableGpuAssistedValidation { false };

    //--------------------------------------------------------------------------
    // Post effect
    //--------------------------------------------------------------------------

    // ポスト設定
    PostEffectDesc mPost {};

    //--------------------------------------------------------------------------
    // Fade
    //--------------------------------------------------------------------------

    float   mFadeAlpha  { 0.0f }; // 0=表示, 1=完全暗転
    Vector3 mFadeColor  { 0, 0, 0 };
    bool    mEnableFade { false };

    //--------------------------------------------------------------------------
    // Geometry
    //--------------------------------------------------------------------------

    std::shared_ptr<class VertexArray> mFullScreenQuad;
    std::shared_ptr<class VertexArray> mSpriteQuad;
    std::shared_ptr<class VertexArray> mSurfaceQuad;

    GeometryStreamPool mGeometryStreams;
    void BeginGeometryFrame(std::size_t frameIndex) { mGeometryStreams.BeginFrame(frameIndex); }
    void ClearGeometryStreams() { mGeometryStreams.Clear(); }

    void CreateFullScreenQuad();
    void CreateSpriteVerts();
    void CreateSurfaceQuad();

    //--------------------------------------------------------------------------
    // Shaders
    //--------------------------------------------------------------------------

    std::string mShaderPath { "ToyLib/Shaders/" };


    //--------------------------------------------------------------------------
    // Visual components
    //--------------------------------------------------------------------------

    std::vector<class VisualComponent*> mVisualComps;

    //--------------------------------------------------------------------------
    // Internal init
    //--------------------------------------------------------------------------

    bool LoadSettings(const std::string& defaultPath, const std::string& userPath);
    virtual bool InitializeShadowMapping() { return false; }

    //--------------------------------------------------------------------------
    // GL / Vulkan 共通のバケット描画
    //--------------------------------------------------------------------------

    void DrawBucket_World(const std::vector<uint32_t>& bucket);
    void DrawBucket_Shadow(const std::vector<uint32_t>& bucket, int cascadeIndex);

    // シャドウ描画時にシェーダー/パイプラインをまとめるためのキー
    //  GL  : ptrGLShader のアドレス（SetActive 削減）
    //  VK  : ptrVKPipeline のアドレス（bind 削減）
    virtual uint64_t GetPipelineSortKey(const PipelineHandle& h) const { return 0; }

    virtual void ApplyState(const RenderItem& it) {};
    virtual void DrawItem(const RenderItem& it, RenderPass pass, int cascadeIndex) {};

    //--------------------------------------------------------------------------
    // DrawPass
    //--------------------------------------------------------------------------

    FrameQueue mFrameQueue;

    void BuildFrameQueue(const class Actor* hidden = nullptr);

    virtual bool BeginFrame() = 0;

    // カスケードのライトVP行列を「今のフレームのカメラ/ライト」から再計算する。
    // BuildFrameQueue() がシャドウキャスターのカリング判定に使うため、
    // DrawShadowPass() より前（BuildFrameQueue 冒頭）で呼ばれる。
    virtual void UpdateShadowLightMatrices() {}

    virtual void DrawShadowPass() = 0;
    virtual void RestoreAfterShadowPass() = 0;

    virtual void DrawBackgroundPass() {}
    virtual void DrawSkyPass() = 0;
    virtual void DrawWorldPass() = 0;
    virtual void DrawOverlayScreenPass() = 0;
    virtual void DrawFadePass() = 0;
    virtual void BeginColorScope(render::Image) {}
    virtual void EndColorScope(render::Image) {}
    virtual void DrawPostEffectPass(const PostEffectStage&, render::Image input, render::Image output) = 0;
    virtual void DrawUIPass() = 0;

    virtual void EndFrame() = 0;

    //--------------------------------------------------------------------------
    // Camera stack
    //--------------------------------------------------------------------------

    struct CameraState
    {
        Matrix4 view;
        Matrix4 proj;
        Matrix4 viewProj;
        Matrix4 invView;
    };

    std::vector<CameraState> mCameraStack;

    void PushCameraState();
    void PopCameraState();
    void SetCameraState(const CameraState& s);
    
};

} // namespace toy
