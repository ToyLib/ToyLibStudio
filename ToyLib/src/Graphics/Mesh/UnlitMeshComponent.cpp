#include "Graphics/Mesh/UnlitMeshComponent.h"

#include "Asset/AssetManager.h"
#include "Asset/Geometry/VertexArray.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"

#include <utility>
#include <vector>

namespace toy {

UnlitMeshComponent::UnlitMeshComponent(Actor* owner, int drawOrder, VisualLayer layer)
    : VisualComponent(owner, drawOrder, layer)
{
    // VisualComponent が持つ既定のスプライト用四角形を外し、メッシュ設定まで空にする。
    mVertexArray.reset();
}

UnlitMeshComponent::~UnlitMeshComponent()
{
    SetVertexArray(nullptr);
}

void UnlitMeshComponent::SetVertexArray(std::shared_ptr<VertexArray> geometry)
{
    // 交換や破棄の前に、以前のフレームが頂点バッファを参照し終わるのを待つ。
    if (mVertexArray && mVertexArray != geometry)
    {
        GetOwner()->GetApp()->GetRenderer()->WaitIdle();
    }
    mVertexArray = std::move(geometry);
}

// 頂点を 3 個ずつ独立した三角形として扱う。空の配列や端数のある入力では現在の形状を解除する。
void UnlitMeshComponent::SetTriangles(std::span<const Vector3> vertices)
{
    if (vertices.empty() || vertices.size() % 3 != 0)
    {
        SetVertexArray(nullptr);
        return;
    }

    std::vector<float> packed;
    std::vector<unsigned int> indices;
    packed.reserve(vertices.size() * 8);
    indices.reserve(vertices.size());
    for (const auto& vertex : vertices)
    {
        packed.insert(packed.end(), {vertex.x, vertex.y, vertex.z, 0, 1, 0, 0, 0});
        indices.push_back(static_cast<unsigned int>(indices.size()));
    }
    SetVertexArray(std::make_shared<VertexArray>(packed.data(), static_cast<unsigned int>(vertices.size()),
                                                 indices.data(), static_cast<unsigned int>(indices.size())));
}

void UnlitMeshComponent::GatherRenderItems(RenderQueue& queue)
{
    if (mVertexArray)
    {
        QueueMesh(queue, *this, *mVertexArray, mStyle, GetDrawOrder());
    }
}

void UnlitMeshComponent::QueueMesh(RenderQueue& queue, const VisualComponent& visual,
                                   VertexArray& geometry, const Style& style, int drawOrder)
{
    const float opacity = Math::Clamp(style.opacity, 0.0f, 1.0f) * visual.GetAlphaMultiplier();
    if (!visual.IsVisible() || opacity <= 0.0f || geometry.GetNumVerts() == 0)
    {
        return;
    }

    auto* owner = visual.GetOwner();
    auto* app = owner->GetApp();
    auto* renderer = app->GetRenderer();
    auto texture = visual.GetTexture();
    if (!texture)
    {
        texture = app->GetAssetManager()->GetWhite1x1Texture();
        if (!texture)
        {
            return;
        }
    }

    RenderItem draw {};
    draw.type = RenderItemType::UnlitMesh;
    draw.texture = renderer->ToHandle(texture);
    draw.layer = visual.GetLayer();
    draw.drawOrder = drawOrder;
    draw.world = Matrix4::CreateTranslation(style.offset) * owner->GetWorldTransform();
    draw.viewProj = renderer->GetViewProjMatrix();
    draw.geometry.ptr = &geometry;
    draw.vertexCount = static_cast<int>(geometry.GetNumVerts());
    draw.indexCount = static_cast<int>(geometry.GetNumIndices());
    draw.cull = style.cullBackFaces ? CullMode::Back : CullMode::None;
    draw.blend = BlendMode::Alpha;
    draw.depthWrite = style.depthWrite;
    draw.payloadIndex = queue.PushUnlitQuad({true, style.color, opacity, style.useFog});
    draw.pipeline = renderer->GetDrawPipeline(draw, "UnlitQuad");
    queue.Push(draw);
}

} // namespace toy
