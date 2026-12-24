#include "Environment/OceanComponent.h"
#include "Environment/OceanHeightMap.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderQueue.h"

namespace toy {

OceanComponent::OceanComponent(Actor* owner, int drawOrder)
    : GroundPlaneComponent(owner, drawOrder)
{
    SetDeepColor(mSurface.deepColor);
}

void OceanComponent::SetWindDirection(const Vector2& direction)
{
    if (direction.LengthSq() > Math::NearZeroEpsilon)
    {
        mSurface.wind = Vector2::Normalize(direction);
    }
}

void OceanComponent::OnUpdate(float deltaTime)
{
    mSurface.time += deltaTime * mWaveSpeed;
    mSurface.foamTime += deltaTime * mShore.foamSpeed;
}

static void ApplyShore(OceanPayload& surface, const OceanShoreSettings& shore)
{
    surface.depthRange = shore.depthColor ? shore.depthRange : 0.f;
    surface.foamStrength = shore.foamEnabled ? shore.foamStrength : 0.f;
    surface.foamWidth = shore.foamWidth;
    surface.foamColor = shore.foamColor;
}

void OceanComponent::PreviewSurface(const OceanPayload& surface, float elapsed,
                                    const OceanShoreSettings& shore, float deltaTime)
{
    const float time = mPreview ? mPreview->time : mSurface.time;
    const float foamTime = mPreview ? mPreview->foamTime : mSurface.foamTime;
    mPreview = surface;
    mPreview->time = time + elapsed;
    mPreview->foamTime = foamTime + deltaTime * shore.foamSpeed;
    ApplyShore(*mPreview, shore);
}

void OceanComponent::PrepareSurface(RenderItem& item, RenderQueue& queue)
{
    auto surface = mPreview.value_or(mSurface);
    if (!mPreview)
    {
        surface.deepColor = SurfaceColor();
        ApplyShore(surface, mShore);
    }
    if (mHeightMap && mHeightMap->texture && (surface.depthRange > 0 || surface.foamStrength > 0))
    {
        surface.mapOrigin = mHeightMap->origin;
        surface.mapExtent = mHeightMap->extent;
        surface.minHeight = mHeightMap->minHeight;
        surface.heightRange = mHeightMap->heightRange;
        item.texture.ptr = mHeightMap->texture.get();
    }
    surface.fog = FogEnabled() ? 1.f : 0.f;
    item.type = RenderItemType::Ocean;
    item.payloadIndex = queue.PushOceanPayload(surface);
    item.pipeline = GetOwner()->GetApp()->GetRenderer()->GetDrawPipeline(item, "Ocean");
}

} // namespace toy
