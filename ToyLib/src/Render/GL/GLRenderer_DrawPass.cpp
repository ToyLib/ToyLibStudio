#include "../RenderGraph.h"
#include "Utils/Log.h"
#include "Render/GL/GLRenderer.h"
#include "GLGpuProfiler.h"
#include "Render/GL/GLRenderTarget.h"

#include "../ShadowCamera.h"
#include "Render/LightingManager.h"
#include "Render/GL/GLShader.h"
#include "Asset/Geometry/VertexArray.h"

#include "Asset/Material/Texture.h"
#include "Render/GL/UniformNamesGL.h"

// GL
#include "glad/glad.h"

namespace toy {

static void SetAlphaBlendFactors()
{
    // RGB は描画色にアルファを掛ける。出力アルファは Vulkan と同じ As + Ad × (1 − As)。
    // 不透明な背景に半透明の物体を重ねても、後段の合成に渡すアルファは 1 のままになる。
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                        GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

//==============================================================================
// GL state apply
//  - RenderItem が要求する描画状態を OpenGL に反映
//==============================================================================
void GLRenderer::ApplyState(const RenderItem& it)
{
    // depth test
    if (it.depthTest)
    {
        glEnable(GL_DEPTH_TEST);
    }
    else
    {
        glDisable(GL_DEPTH_TEST);
    }

    // depth func
    if (it.type == RenderItemType::SkyDome)
    {
        glDepthFunc(GL_LEQUAL);
    }
    else
    {
        glDepthFunc(GL_LESS);
    }

    // depth write
    glDepthMask(it.depthWrite ? GL_TRUE : GL_FALSE);

    // blend
    if (it.blend == BlendMode::Opaque)
    {
        glDisable(GL_BLEND);
    }
    else
    {
        glEnable(GL_BLEND);

        if (it.blend == BlendMode::Additive)
        {
            glBlendFunc(GL_ONE, GL_ONE);
        }
        else
        {
            SetAlphaBlendFactors();
        }
    }

    // cull
    if (it.cull == CullMode::None)
    {
        glDisable(GL_CULL_FACE);
    }
    else
    {
        glEnable(GL_CULL_FACE);
        glCullFace(it.cull == CullMode::Back ? GL_BACK : GL_FRONT);
    }

    // front face
    // NOTE: VK は SceneCapture 描画でも viewport.height を負値にして正立させており
    //       front face を反転していない。GL 側だけ反転すると VK と culling 結果が
    //       食い違い、地面などが欠けて背景色(フォグ色)が透けて見える原因になるため
    //       ここでは反転しない（VK と同じ仕様に統一）。
    glFrontFace(it.frontFace == FrontFace::CCW ? GL_CCW : GL_CW);

    // color mask (default)
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

//==============================================================================
// Helpers (cpp internal)
//==============================================================================

namespace {

inline bool ValidateGeometryForDraw(const RenderItem& it)
{
    const bool isParticle = (it.type == RenderItemType::Particle);

    if (!isParticle)
    {
        if (!it.geometry.ptr)
        {
            return false;
        }

        const bool hasElements = (it.indexCount  > 0);
        const bool hasArrays   = (it.vertexCount > 0);
        if (!hasElements && !hasArrays)
        {
            return false;
        }
    }
    else
    {
        if (it.gpuVAO == 0 || it.instanceCount <= 0 || it.indexCount <= 0)
        {
            return false;
        }
    }

    return true;
}

inline void SetCommonUniforms(IRenderer& r,
                              const RenderItem& it,
                              RenderPass pass,
                              int cascadeIndex)
{
    auto* sh = it.pipeline.ptrGLShader;
    if (!sh)
    {
        return;
    }

    using namespace toy::glsl;

    //========================================================
    // World/UI : contract(v1)
    //  - viewProj は SceneUBO（binding=1）経由で供給される
    //  - Object::World のみ per-draw で設定する
    //========================================================
    if (pass == RenderPass::World || pass == RenderPass::UI)
    {
        sh->SetMatrixUniform(Object::World, it.world);
        return;
    }

    //========================================================
    // Shadow : contract(v2)
    //  - lightVP は ShadowSceneUBO（binding=2）経由で供給される
    //  - Object::World のみ per-draw で設定する
    //========================================================
    if (pass == RenderPass::Shadow)
    {
        sh->SetMatrixUniform(Object::World, it.world);
        return;
    }
}
inline void DrawDefaultGeometry_GL(IRenderer& r, const RenderItem& it)
{
    if (it.type == RenderItemType::Particle)
    {
        glBindVertexArray(it.gpuVAO);

        glDrawElementsInstanced(
            GL_TRIANGLES,
            it.indexCount,
            GL_UNSIGNED_INT,
            nullptr,
            it.instanceCount);

        glBindVertexArray(0);

        r.AddDrawCall();
        return;
    }

    it.geometry.ptr->SetActive();

    GLenum mode = GL_TRIANGLES;
    switch (it.topology)
    {
        case PrimitiveTopology::Triangles: mode = GL_TRIANGLES; break;
        case PrimitiveTopology::Lines:     mode = GL_LINES;     break;
        default:                           mode = GL_TRIANGLES; break;
    }

    if (it.indexCount > 0)
    {
        glDrawElements(mode, it.indexCount, GL_UNSIGNED_INT, nullptr);
    }
    else
    {
        glDrawArrays(mode, 0, it.vertexCount);
    }

    r.AddDrawCall();
}

} // unnamed namespace

//==============================================================================
// DrawItem
//==============================================================================

void GLRenderer::DrawItem(const RenderItem& it, RenderPass pass, int cascadeIndex)
{
    if (!ValidateGeometryForDraw(it))
    {
        return;
    }

    ApplyState(it);

    if (!it.pipeline.ptrGLShader)
    {
        return;
    }
    it.pipeline.ptrGLShader->SetActive();

    SetCommonUniforms(*this, it, pass, cascadeIndex);

    if (!DispatchItem(it, pass, cascadeIndex))
    {
        DrawDefaultGeometry_GL(*this, it);
    }
}


//==============================================================================
// Frame begin/end
//==============================================================================

bool GLRenderer::BeginFrame()
{
    BeginGeometryFrame(0);
    const int width = static_cast<int>(mScreenWidth);
    const int height = static_cast<int>(mScreenHeight);
    auto prepare = [&](std::shared_ptr<IRenderTarget>& target) {
        if (target && target->GetWidth() == width && target->GetHeight() == height)
        {
            return true;
        }
        if (target)
        {
            target->Unload();
        }
        target = std::make_shared<GLRenderTarget>();
        if (target->Create(width, height))
        {
            return true;
        }
        target.reset();
        return false;
    };
    if (mGraph->Has(render::Image::Scene) &&
        (!prepare(mSceneRT) || !mFullScreenQuad || !GetShader("PostEffect") ||
         (mGraph->Has(render::Image::Mid) && !prepare(mPostMidRT))))
    {
        toy::LogError("[GLRenderer] Post effect preparation failed");
        return false;
    }
    static_cast<GLGpuProfiler&>(*mProfiler).Begin();
    return true;
}

void GLRenderer::BeginColorScope(render::Image output)
{
    if (output == render::Image::Scene)
    {
        mSceneRT->Bind();
    }
    else if (output == render::Image::Mid)
    {
        mPostMidRT->Bind();
    }
    else
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    glViewport(0, 0, (GLsizei)mScreenWidth, (GLsizei)mScreenHeight);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void GLRenderer::EndFrame()
{
    // Vsync待ちはSDL_GL_SwapWindow()内で発生する(SDL_GL_SetSwapInterval(1)時)。
    //   VKRenderer同様、待ち時間をmFrameWaitTimeMsに記録し、Application側で
    //   RenderTimeMsから除外できるようにする。
    Uint64 swapBegin = SDL_GetPerformanceCounter();

    SDL_GL_SwapWindow(mWindow);

    Uint64 swapEnd = SDL_GetPerformanceCounter();
    mFrameWaitTimeMs = static_cast<float>((swapEnd - swapBegin) * 1000.0
                        / static_cast<double>(SDL_GetPerformanceFrequency()));
}

//==============================================================================
// Shadow light matrices
//  - カメラ/ライトの現在状態から各カスケードの lightVP を計算する。
//  - BuildFrameQueue() がシャドウキャスターのカリング判定に使うため、
//    DrawShadowPass() より前（BuildFrameQueue 冒頭）で呼ばれる。
//==============================================================================
void GLRenderer::UpdateShadowLightMatrices()
{
    const ShadowCamera camera{
        .width = mShadowOrthoWidth,
        .height = mShadowOrthoHeight,
        .nearPlane = mShadowNear,
        .farPlane = mShadowFar,
        .lightDistance = 50.0f,
        .snapWidth = mShadowFBOWidth,
        .snapHeight = mShadowFBOHeight
    };
    const auto matrices = camera.Build(mInvView.GetTranslation(), mInvView.GetZAxis(),
                                       mLightingManager->GetLightDirection());
    for (int i = 0; i < kShadowCascadeCount; ++i)
    {
        mLightSpaceMatrix[i] = matrices[i];
    }
}

//==============================================================================
// Shadow pass
//==============================================================================
void GLRenderer::DrawShadowPass()
{
    GLint prevFBO = 0;
    GLint prevVP[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);
    glGetIntegerv(GL_VIEWPORT, prevVP);

    //---------------------------------------------------------
    // Shadow pass state
    //---------------------------------------------------------
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    // Vulkan 相当の depth bias
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.75f, 1.25f);

    // depth のみ書く
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);

    //---------------------------------------------------------
    // Render cascades
    //  - mLightSpaceMatrix[i] は UpdateShadowLightMatrices()（BuildFrameQueue 内）で計算済み
    //---------------------------------------------------------
    for (int i = 0; i < mActiveShadowMaps; ++i)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, mShadowFBO[i]);
        const bool spot = i >= kShadowCascadeCount;
        glViewport(0, 0, spot ? kSpotShadowSize : mShadowFBOWidth, spot ? kSpotShadowSize : mShadowFBOHeight);

        glClear(GL_DEPTH_BUFFER_BIT);

        // ShadowSceneUBO（binding=2）にこのカスケードの lightVP を供給する
        UploadShadowUBO(GetLightSpaceMatrix(i));

        DrawBucket_Shadow(mFrameQueue.buckets.shadowCaster[i], i);
    }

    //---------------------------------------------------------
    // Restore state
    //---------------------------------------------------------
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    glDisable(GL_POLYGON_OFFSET_FILL);

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFBO);
    glViewport(prevVP[0], prevVP[1], prevVP[2], prevVP[3]);
}

void GLRenderer::RestoreAfterShadowPass()
{
    glViewport(0, 0, (GLsizei)mScreenWidth, (GLsizei)mScreenHeight);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);

    glDisable(GL_STENCIL_TEST);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    glEnable(GL_BLEND);
    SetAlphaBlendFactors();

    // シャドウパス終了後に SceneUBO をアップロードする。
    // ここで行う理由:
    //   - BuildFrameQueue() で更新した mLightSpaceMatrix[] を反映する
    //   - DrawSkyPass / DrawWorldPass より前に必ず呼ばれる
    //   - シャドウ無効時も RestoreAfterShadowPass() は呼ばれる
    UploadSceneUBO();
}


//================================= =============================================
// Individual passes
//==============================================================================

void GLRenderer::DrawBackgroundPass()
{
    DrawBucket_World(mFrameQueue.buckets.background2D);
}

void GLRenderer::DrawSkyPass()
{
    if (mFrameQueue.buckets.sky.empty())
    {
        return;
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);

    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    DrawBucket_World(mFrameQueue.buckets.sky);

    glDepthMask(GL_TRUE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    glEnable(GL_BLEND);
    SetAlphaBlendFactors();
}


void GLRenderer::DrawWorldPass()
{
    // 2) WORLD OPAQUE
    {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);

        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);

        glDisable(GL_BLEND);

        DrawBucket_World(mFrameQueue.buckets.worldOpaque);

        glEnable(GL_BLEND);
        SetAlphaBlendFactors();
    }

    // 3) WORLD EFFECT (PRE)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);

        glDisable(GL_CULL_FACE);

        glEnable(GL_BLEND);
        SetAlphaBlendFactors();

        DrawBucket_World(mFrameQueue.buckets.effectPre);

        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
    }

    // 4) WORLD TRANSPARENT
    {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);

        glEnable(GL_BLEND);
        SetAlphaBlendFactors();

        DrawBucket_World(mFrameQueue.buckets.worldTransparent);

        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
    }

    // 5) WORLD EFFECT (OVERLAY)
    {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);

        glDisable(GL_CULL_FACE);

        glEnable(GL_BLEND);
        SetAlphaBlendFactors();

        DrawBucket_World(mFrameQueue.buckets.effectOverlay);

        glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
    }
}
void GLRenderer::DrawOverlayScreenPass()
{
    if (mFrameQueue.buckets.overlayScreen.empty())
    {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glEnable(GL_BLEND);
    SetAlphaBlendFactors();

    DrawBucket_World(mFrameQueue.buckets.overlayScreen);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
}

void GLRenderer::DrawFadePass()
{
    if (!mEnableFade)
    {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glEnable(GL_BLEND);
    SetAlphaBlendFactors();

    auto sh = GetShader("Fade");
    if (!sh)
    {
        return;
    }

    sh->SetActive();
    sh->SetVectorUniform("uColor", mFadeColor);
    sh->SetFloatUniform("uAlpha", mFadeAlpha);

    if (!mFullScreenQuad)
    {
        return;
    }
    mFullScreenQuad->SetActive();
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    AddDrawCall();

    glDisable(GL_BLEND);
}
void GLRenderer::DrawUIPass()
{
    if (mFrameQueue.buckets.ui.empty())
    {
        return;
    }

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    glEnable(GL_BLEND);
    SetAlphaBlendFactors();

    DrawBucket_World(mFrameQueue.buckets.ui);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
}

void GLRenderer::DrawPostEffectPass(const PostEffectStage& stage, render::Image source, render::Image)
{
    using namespace toy::glsl;
    auto input = (source == render::Image::Mid ? mPostMidRT : mSceneRT)->GetColorTexture();
    auto sh = GetShader("PostEffect");
    if (!input || !sh)
    {
        return;
    }
    const float timeSec = static_cast<float>(SDL_GetTicks()) * 0.001f;
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);

    sh->SetActive();

    input->SetActive(0);
    sh->SetTextureUniform(Post::SceneTex, 0);

    sh->SetIntUniform  (Post::PostType,   (int)stage.type);
    sh->SetFloatUniform(Post::Intensity,  stage.intensity);
    sh->SetFloatUniform(Post::Time,       timeSec);
    sh->SetIntUniform  (Post::FlipY,      0);

    mFullScreenQuad->SetActive();
    glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
    AddDrawCall();

    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

bool GLRenderer::AcceptCapture(const SceneCaptureRequest& req, size_t) const
{
    return req.rt && req.rt->GetWidth() > 0 && req.rt->GetHeight() > 0;
}

void GLRenderer::DrawToRenderTarget(const SceneCaptureRequest& req)
{
    if (!req.rt)
    {
        return;
    }

    //==========================================================================
    // Save current framebuffer state
    //==========================================================================
    GLint prevFBO = 0;
    GLint prevVP[4] = {};
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);
    glGetIntegerv(GL_VIEWPORT, prevVP);

    //==========================================================================
    // Save rasterizer state
    //==========================================================================
    GLboolean wasCull = glIsEnabled(GL_CULL_FACE);
    GLint prevFrontFace = GL_CCW;
    GLint prevCullFace = GL_BACK;
    glGetIntegerv(GL_FRONT_FACE, &prevFrontFace);
    glGetIntegerv(GL_CULL_FACE_MODE, &prevCullFace);

    //==========================================================================
    // Bind render target
    //==========================================================================
    req.rt->Bind();
    glViewport(0, 0,
        static_cast<GLsizei>(req.rt->GetWidth()),
        static_cast<GLsizei>(req.rt->GetHeight()));

    //==========================================================================
    // Reset GL state for SceneCapture
    //==========================================================================
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);

    //==========================================================================
    // Clear target
    //==========================================================================
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    {
        SceneCaptureScope capture(*this, req);
        // Shadow Pass より前なので、キャプチャ用カメラで SceneUBO を更新する。
        // FBO の上下反転は RenderSurface.frag の uFlipY が担当する。
        BuildFrameQueue(req.hiddenActor.Resolve());
        UploadSceneUBO();
        DrawCaptureItems(req);
    }

    //==========================================================================
    // Restore rasterizer state
    //==========================================================================
    if (wasCull)
    {
        glEnable(GL_CULL_FACE);
        glCullFace(prevCullFace);
    }
    else
    {
        glDisable(GL_CULL_FACE);
    }
    glFrontFace(prevFrontFace);

    //==========================================================================
    // Restore framebuffer
    //==========================================================================
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFBO));
    glViewport(prevVP[0], prevVP[1], prevVP[2], prevVP[3]);
}

} // namespace toy
