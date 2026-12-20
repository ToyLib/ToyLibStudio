#include "Environment/GroundPlaneComponent.h"
#include "Asset/Geometry/VertexArray.h"
#include "Asset/Material/Material.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderQueue.h"

namespace toy {

GroundPlaneComponent::GroundPlaneComponent(Actor* owner, int drawOrder)
    : VisualComponent(owner, drawOrder, VisualLayer::Object3D)
    , mMaterial(std::make_shared<Material>())
{
    constexpr float positions[] = {
        -0.5f, 0, -0.5f, -0.5f, 0, 0.5f,
         0.5f, 0,  0.5f,  0.5f, 0,-0.5f
    };
    constexpr float normals[] = {0,1,0, 0,1,0, 0,1,0, 0,1,0};
    constexpr float uv[] = {0,0, 0,1, 1,1, 1,0};
    constexpr unsigned indices[] = {0,1,2, 0,2,3};
    mVertexArray = std::make_shared<VertexArray>(4, positions, normals, uv, 6, indices);
    SetColor(Vector3(1, 1, 1));
}

std::vector<Polygon> GroundPlaneComponent::GetGroundPolygons() const
{
    if (mPlacement.followCamera)
    {
        return {};
    }
    const auto center = GetOwner()->GetWorldTransform().GetTranslation();
    return mVertexArray->GetWorldPolygons(mPlacement.WorldMatrix(Vector3::Zero, center));
}

void GroundPlaneComponent::SetColor(const Vector3& color)
{
    mMaterial->SetDiffuseColor(color);
}

Matrix4 GroundPlaneComponent::RenderWorldMatrix() const
{
    const auto* renderer = GetOwner()->GetApp()->GetRenderer();
    return mPlacement.WorldMatrix(renderer->GetInvViewMatrix().GetTranslation(),
                                  GetOwner()->GetRenderWorldTransform().GetTranslation());
}

void GroundPlaneComponent::GatherRenderItems(RenderQueue& queue)
{
    if (!mIsVisible)
    {
        return;
    }

    auto* renderer = GetOwner()->GetApp()->GetRenderer();

    RenderItem item{};
    item.pass = RenderPass::World;
    item.layer = mLayer;
    item.drawOrder = GetDrawOrder();
    item.geometry.ptr = mVertexArray.get();
    item.topology = PrimitiveTopology::Triangles;
    item.indexCount = mVertexArray->GetNumIndices();
    item.world = RenderWorldMatrix();
    item.viewProj = renderer->GetViewMatrix() * renderer->GetProjectionMatrix();
    item.blend = BlendMode::Opaque;
    item.depthTest = true;
    item.depthWrite = true;
    item.cull = CullMode::None;
    PrepareSurface(item, queue);
    queue.Push(item);
}

const Vector3& GroundPlaneComponent::SurfaceColor() const
{
    return mMaterial->GetDiffuseColor();
}

void GroundPlaneComponent::PrepareSurface(RenderItem& item, RenderQueue& queue)
{
    auto* renderer = GetOwner()->GetApp()->GetRenderer();
    MeshPayload payload{};
    payload.groundTileSize = mTileSize;
    payload.groundFog = mFogEnabled;
    item.type = RenderItemType::Mesh;
    item.payloadIndex = queue.PushMeshPayload(payload);
    item.pipeline = renderer->GetMeshPipeline(item);
    mMaterial->SetDiffuseMap(mTexture);
    item.material = renderer->ToHandle(mMaterial);
    item.texture.ptr = mTexture.get();
}

} // namespace toy
