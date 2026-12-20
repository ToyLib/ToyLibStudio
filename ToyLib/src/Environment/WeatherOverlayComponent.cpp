#include "Environment/WeatherOverlayComponent.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Asset/Geometry/VertexArray.h"
#include "Render/IRenderer.h"
#include "Physics/PhysWorld.h"
#include "Utils/MathUtil.h"

#include "Environment/EnvironmentSystem.h"

namespace toy {

WeatherOverlayComponent::WeatherOverlayComponent(Actor* a, int drawOrder, VisualLayer layer)
    : VisualComponent(a, drawOrder, layer)
{
    auto* app = GetOwner()->GetApp();
    if (!app)
    {
        return;
    }

    auto* renderer = app->GetRenderer();
    if (!renderer)
    {
        return;
    }

    mPipelineName = "WeatherOverlay";
    mVertexArray  = renderer->GetFullScreenQuad();
}

// 現在の天候と画面効果の強さから、カメラの手前に重ねる描画要求を作る。
void WeatherOverlayComponent::GatherRenderItems(RenderQueue& outQueue)
{
    if (!mIsVisible)
    {
        return;
    }
    if (!mVertexArray)
    {
        return;
    }

    auto* app = GetOwner()->GetApp();
    if (!app)
    {
        return;
    }

    auto* renderer = app->GetRenderer();
    auto* phys     = app->GetPhysWorld();
    if (!renderer || !phys)
    {
        return;
    }

    const auto& env = *app->GetEnvironmentSystem();
    const auto& state = env.State();
    const float screenW = renderer->GetScreenWidth();
    const float screenH = renderer->GetScreenHeight();
    // 画面サイズが確定するまでは、ピクセル座標から UV への変換を行わない。
    if (screenW <= 0.0f || screenH <= 0.0f)
    {
        return;
    }

    //==========================================================
    // フレアの強さを決めるには、天候に加えて描画中のカメラと遮蔽物の情報が必要になる。
    // 光の進行方向が下向きなら、カメラからその逆方向に太陽を投影する。
    //==========================================================
    float   flareIntensity = 0.0f;
    Vector2 sunUv(0.0f, 0.0f);

    if (state.overlay.flare > 0.001f)
    {
        if (state.sunDirection.y < 0.0f)
        {
            const Vector3 camPos      = renderer->GetCameraPosition();
            const Vector3 sunWorldPos = camPos - state.sunDirection * 200.0f;

            const ScreenProjectResult sc = renderer->WorldToScreen(sunWorldPos);

            if (sc.visible)
            {
                sunUv.x = sc.screen.x / screenW;
                sunUv.y = 1.0f - sc.screen.y / screenH;

                Vector3 dirCamToSun = Vector3::Normalize(sunWorldPos - camPos);

                const float startOffset = 20.0f;
                const Vector3 rayOrigin = camPos + dirCamToSun * startOffset;

                const float maxDist = (sunWorldPos - rayOrigin).Length();

                RaycastHit hit;
                const bool hitSomething = phys->Queries().Raycast(
                    rayOrigin,
                    dirCamToSun,
                    maxDist,
                    {.anyOf = C_WALL | C_GROUND | C_CEILING | C_ENEMY_TEAM},
                    hit
                );

                if (!hitSomething)
                {
                    flareIntensity = state.overlay.flare;
                }
            }
        }
    }

    //==========================================================
    // 2) Payload
    //==========================================================
    OverlayPayload op{};
    op.time = env.EffectSeconds();

    op.rainAmount = state.overlay.rain;
    op.fogAmount  = state.overlay.mist;
    op.snowAmount = state.overlay.snow;

    op.resolution = Vector2(screenW, screenH);

    op.flareIntensity = flareIntensity;
    op.sunPos         = sunUv;
    op.flareColor     = Vector3(1.f, .9f, .7f);

    const uint32_t payloadIndex = outQueue.PushOverlayPayload(op);

    //==========================================================
    // 3) RenderItem
    //==========================================================
    RenderItem it{};
    it.pass      = RenderPass::World;
    it.layer     = VisualLayer::OverlayScreen;
    it.drawOrder = GetDrawOrder();

    it.type     = RenderItemType::Overlay;

    it.depthTest  = false;
    it.depthWrite = false;
    it.blend      = BlendMode::Alpha;

    it.cull      = CullMode::None;
    it.frontFace = FrontFace::CCW;

    it.pipeline     = renderer->GetPipelineHandle(mPipelineName);
    it.geometry.ptr = mVertexArray.get();
    it.indexCount   = mVertexArray->GetNumIndices();

    it.payloadIndex = payloadIndex;

    it.blend = BlendMode::Alpha;
    if (flareIntensity > 0.0f)
    {
        it.blend = BlendMode::Additive;
    }
    
    outQueue.Push(it);

}

} // namespace toy
