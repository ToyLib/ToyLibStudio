#include "Graphics/Mesh/PrimitiveComponent.h"
#include "Asset/AssetManager.h"
#include "Asset/Material/Material.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/UnlitMeshComponent.h"
#include "Graphics/Mesh/WireframeComponent.h"
#include "Render/IRenderer.h"

namespace toy
{
using geometry::Shape;

PrimitiveComponent::PrimitiveComponent(Actor* owner, int drawOrder, VisualLayer layer)
    : MeshComponent(owner, drawOrder, layer), mMaterial(std::make_shared<Material>())
{
    SetColor(Vector3{1, 1, 1});
    mMaterial->SetSpecPower(24);
}

bool PrimitiveComponent::SetBox(const Vector3& size)
{
    return SetShape({Shape::Box, size.x, size.y, size.z});
}

bool PrimitiveComponent::SetPlane(float width, float depth)
{
    return SetShape({Shape::Plane, width, depth});
}

bool PrimitiveComponent::SetSphere(float radius, unsigned segments, unsigned hemisphere)
{
    return SetShape({Shape::Sphere, radius, 0, 0, segments, hemisphere});
}

bool PrimitiveComponent::SetCylinder(float radius, float height, unsigned segments)
{
    return SetShape({Shape::Cylinder, radius, height, 0, segments});
}

bool PrimitiveComponent::SetCone(float radius, float height, unsigned segments)
{
    return SetShape({Shape::Cone, radius, height, 0, segments});
}

bool PrimitiveComponent::SetCapsule(float radius, float height, unsigned segments, unsigned hemisphere)
{
    return SetShape({Shape::Capsule, radius, height, 0, segments, hemisphere});
}

bool PrimitiveComponent::SetRing(float inner, float outer, unsigned segments)
{
    return SetShape({Shape::Ring, inner, outer, 0, segments});
}

bool PrimitiveComponent::SetGrid(float width, float depth, unsigned xDivisions, unsigned zDivisions)
{
    return SetShape({Shape::Grid, width, depth, 0, xDivisions, zDivisions});
}

void PrimitiveComponent::SetColor(const Vector3& color)
{
    mMaterial->SetDiffuseColor(color);
}
const Vector3& PrimitiveComponent::GetColor() const
{
    return mMaterial->GetDiffuseColor();
}

void PrimitiveComponent::SetTexture(std::shared_ptr<Texture> texture)
{
    mMaterial->SetDiffuseMap(texture);
    VisualComponent::SetTexture(std::move(texture));
}

PrimitiveDrawMode PrimitiveComponent::GetDrawMode() const
{
    return mShape && mShape->shape == Shape::Grid ? PrimitiveDrawMode::Wire : mMode;
}

bool PrimitiveComponent::SetShape(const geometry::PrimitiveSpec& shape)
{
    if (mShape == shape)
    {
        return true;
    }
    auto* app = GetOwner()->GetApp();
    const bool wire = shape.shape == Shape::Grid || mMode == PrimitiveDrawMode::Wire;
    auto buffer = app->GetAssetManager()->GetPrimitiveCache().Get(shape, wire);
    if (!buffer)
    {
        return false;
    }

    // 以前のフレームから参照されている可能性があるバッファを交換する。
    if (mShape)
    {
        app->GetRenderer()->WaitIdle();
    }
    mShape = shape;
    mLines.reset();
    SetMesh(nullptr);
    if (wire)
    {
        mLines = std::move(buffer);
    }
    else
    {
        SetGeometry(std::move(buffer), mMaterial);
    }
    return true;
}

void PrimitiveComponent::SetDrawMode(PrimitiveDrawMode mode)
{
    mMode = mode;
    if (!mShape)
    {
        return;
    }
    auto& cache = GetOwner()->GetApp()->GetAssetManager()->GetPrimitiveCache();
    if (GetDrawMode() == PrimitiveDrawMode::Wire)
    {
        if (!mLines)
        {
            mLines = cache.Get(*mShape, true);
        }
    }
    else if (!GetVertexArray(0))
    {
        SetGeometry(cache.Get(*mShape, false), mMaterial);
    }
}

void PrimitiveComponent::GatherRenderItems(RenderQueue& queue)
{
    if (!mShape || !IsVisible())
    {
        return;
    }
    switch (GetDrawMode())
    {
    case PrimitiveDrawMode::Lit:
        MeshComponent::GatherRenderItems(queue);
        break;
    case PrimitiveDrawMode::Unlit:
        if (auto geometry = GetVertexArray(0))
        {
            UnlitMeshComponent::QueueMesh(queue, *this, *geometry, {.color = GetColor(), .offset = GetLocalPosition()}, GetDrawOrder());
        }
        break;
    case PrimitiveDrawMode::Wire:
        if (mLines && GetAlphaMultiplier() > 0)
        {
            WireframeComponent::QueueSegments(queue, *this, *mLines, true,
                                              Matrix4::CreateTranslation(GetLocalPosition()) * GetOwner()->GetWorldTransform(),
                                              GetColor(), GetDrawOrder(), true);
        }
        break;
    }
}

void PrimitiveComponent::GatherShadowItems(RenderQueue& queue)
{
    if (GetDrawMode() == PrimitiveDrawMode::Lit)
    {
        MeshComponent::GatherShadowItems(queue);
    }
}

} // namespace toy
