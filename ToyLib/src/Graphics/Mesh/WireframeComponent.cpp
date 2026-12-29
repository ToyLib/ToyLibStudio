// Graphics/Mesh/WireframeComponent.cpp
#include "Graphics/Mesh/WireframeComponent.h"

#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Asset/Geometry/VertexArray.h"

namespace toy {

namespace {

// 端点を 2 個ずつ組にして独立した線分を描く。組にならない入力は受け付けない。
std::shared_ptr<VertexArray> UploadLines(std::span<const Vector3> endpoints)
{
    if (endpoints.empty() || endpoints.size() % 2 != 0)
    {
        return {};
    }

    std::vector<float> vertices;
    std::vector<unsigned int> indices;
    vertices.reserve(endpoints.size() * 8);
    indices.reserve(endpoints.size());
    for (const auto& point : endpoints)
    {
        vertices.insert(vertices.end(), {point.x, point.y, point.z, 0, 1, 0, 0, 0});
        indices.push_back(static_cast<unsigned int>(indices.size()));
    }
    return std::make_shared<VertexArray>(vertices.data(), static_cast<unsigned int>(endpoints.size()),
                                         indices.data(), static_cast<unsigned int>(indices.size()));
}

} // namespace

WireframeComponent::WireframeComponent(Actor* owner, int drawOrder, VisualLayer layer)
    : VisualComponent(owner, drawOrder, layer)
{
}

void WireframeComponent::SetLines(std::span<const Vector3> endpoints)
{
    // 以前の線を描いたフレームがバッファを参照している場合に備えてから差し替える。
    if (mWireGeometry)
    {
        GetOwner()->GetApp()->GetRenderer()->WaitIdle();
    }
    SetVertexArray(UploadLines(endpoints), true);
}

void WireframeComponent::SetPolyline(std::span<const Vector3> points, bool closed)
{
    mPolylinePoints.assign(points.begin(), points.end());
    mDrawPolyline = true;
    mClosedPolyline = closed;
}

void WireframeComponent::SetPolygonOutline(std::span<const Vector3> vertices)
{
    std::vector<Vector3> endpoints;
    if (vertices.size() >= 3)
    {
        endpoints.reserve(vertices.size() * 2);
        for (std::size_t i = 0; i < vertices.size(); ++i)
        {
            endpoints.push_back(vertices[i]);
            endpoints.push_back(vertices[(i + 1) % vertices.size()]);
        }
    }
    SetLines(endpoints);
}

void WireframeComponent::GatherRenderItems(RenderQueue& queue)
{
    QueueLines(queue, GetDrawOrder());
}

void WireframeComponent::QueueLines(RenderQueue& queue, int drawOrder) const
{
    QueueLines(queue, drawOrder, GetOwner()->GetWorldTransform());
}

void WireframeComponent::QueueLines(RenderQueue& queue, int drawOrder, const Matrix4& world) const
{
    if (!IsVisible() || GetAlphaMultiplier() <= 0.0f)
    {
        return;
    }
    if (mDrawPolyline)
    {
        auto* renderer = GetOwner()->GetApp()->GetRenderer();
        if (auto* geometry = renderer->UploadPolyline(mPolylinePoints, mClosedPolyline))
        {
            QueueLines(queue, *geometry, true, world, mColor, drawOrder);
        }
    }
    else if (mWireGeometry)
    {
        QueueLines(queue, *mWireGeometry, mIndexed, world,
                   mColor, drawOrder);
    }
}

void WireframeComponent::QueueLines(RenderQueue& queue, VertexArray& geometry, bool indexed,
                                    const Matrix4& world, const Vector3& color, int drawOrder) const
{
    QueueSegments(queue, *this, geometry, indexed, world, color, drawOrder, mDepthWrite, mPipelineName);
}

void WireframeComponent::QueueSegments(RenderQueue& queue, const VisualComponent& visual,
                                        VertexArray& geometry, bool indexed, const Matrix4& world,
                                        const Vector3& color, int drawOrder, bool depthWrite,
                                        const std::string& pipeline)
{
    auto* renderer = visual.GetOwner()->GetApp()->GetRenderer();
    RenderItem item {};
    item.layer = visual.GetLayer();
    item.drawOrder = drawOrder;
    // 単色の線として、デバッグ描画と同じ描画処理や色データを使う。
    item.type = RenderItemType::Debug;
    item.geometry.ptr = &geometry;
    item.topology = PrimitiveTopology::Lines;
    item.vertexCount = indexed ? 0 : static_cast<int>(geometry.GetNumVerts());
    item.indexCount = indexed ? static_cast<int>(geometry.GetNumIndices()) : 0;
    item.world = world;
    item.viewProj = renderer->GetViewMatrix() * renderer->GetProjectionMatrix();
    item.blend = BlendMode::Alpha;
    item.depthWrite = depthWrite;
    item.cull = CullMode::None;
    item.payloadIndex = queue.PushDebugPayload({color, visual.GetAlphaMultiplier()});
    item.pipeline = renderer->GetDrawPipeline(item, pipeline);
    queue.Push(item);
}

} // namespace toy
