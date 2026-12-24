#pragma once

#include "Render/IRenderer.h"
#include <SDL3/SDL.h>

namespace toy
{

// DrawDispatch.cpp が持つボーンパレット UBO の解放（コンテキスト破棄前に呼ぶ）
void ReleaseBonePaletteUBO();

//=============================================================================
// GLRenderer
//  共通の描画キューを OpenGL で処理する。
//  シェーダーや共有バッファなどの GPU リソースはコンテキストの破棄前に解放する。
//=============================================================================
class GLRenderer : public IRenderer
{
public:
    GLRenderer();
    virtual ~GLRenderer();
    
    
    //--------------------------------------------------------------------------
    // Initialize / Shutdown
    //--------------------------------------------------------------------------
    bool Initialize(const class Application* app) override;
    void Shutdown() override;
    void UnloadData() override;
    
    void OnWindowResized(int pixelW, int pixelH) override;

    void SetVSync(bool enable) override;

    std::shared_ptr<class GLShader> GetShader(const std::string& name);

    PipelineHandle GetPipelineHandle(const std::string& name) override;

    std::shared_ptr<class Texture> GetShadowMapTexture(int cascadeIndex) const override;
    Matrix4 GetLightSpaceMatrix(int cascadeIndex) const override;
    
    void SetClearColor(const Vector3& color) override;
    
    std::shared_ptr<class IRenderTarget> CreateRenderTarget() override;
    
protected:
    void     ApplyState(const RenderItem& it) override;
    void     DrawItem(const RenderItem& it, RenderPass pass, int cascadeIndex) override;
    uint64_t GetPipelineSortKey(const PipelineHandle& h) const override;

    bool InitializeShadowMapping() override;
    
    bool AcceptCapture(const SceneCaptureRequest&, size_t) const override;
    void DrawToRenderTarget(const struct SceneCaptureRequest& req) override;
    
    bool BeginFrame() override;
    void EndFrame() override;

    void UpdateShadowLightMatrices() override;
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

private:
    // メインシーン（ポスト用）RenderTarget
    std::shared_ptr<IRenderTarget> mSceneRT;

    // 2段ポストエフェクト用の中間RenderTarget（stage0の出力 / stage1の入力）
    std::shared_ptr<IRenderTarget> mPostMidRT;

    void DrawItem_Shadow(const RenderItem& it);
    void DrawItem_Sprite(const RenderItem& it);
    void DrawItem_Mesh(const RenderItem& it);
    void DrawItem_SkinnedMesh(const RenderItem& it);
    void DrawItem_UnlitQuad(const RenderItem& it);
    void DrawItem_Ocean(const RenderItem& it);
    void DrawItem_SkyDome(const RenderItem& it);
    void DrawItem_Overlay(const RenderItem& it);
    void DrawItem_Debug(const RenderItem& it);
    void DrawItem_Surface(const RenderItem& it);
    void DrawItem_PointCloud(const RenderItem& it);
    void DrawItem_Particle(const RenderItem& it);

    std::shared_ptr<Texture> mMeshFallback;
    SDL_GLContext mGLContext        { nullptr };
    // mIsDrawingCapture は IRenderer 側で共有定義（BuildFrameQueue が参照するため）

    // Shadow mapping リソース（GL 固有 — IRenderer には置かない）
    uint32_t mShadowFBO[kShadowMapCount] {};
    std::shared_ptr<class Texture> mShadowMapTexture[kShadowMapCount];
    Matrix4  mLightSpaceMatrix[kShadowCascadeCount] {};

    // Scene UBO（フレーム単位のシーンデータを一括転送）
    uint32_t mSceneUBO { 0 };
    void   CreateSceneUBO();
    void   UploadSceneUBO();

    // Shadow Scene UBO（カスケードごとの lightVP。VK の ShadowSceneUBO に相当）
    uint32_t mShadowUBO { 0 };
    void   CreateShadowUBO();
    void   UploadShadowUBO(const Matrix4& lightVP);

    std::unordered_map<std::string, std::shared_ptr<class GLShader>> mShaders;
    bool LoadShaders();
    
};

} // namespace toy
