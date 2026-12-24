#include "Graphics/Effect/PointCloudComponent.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Render/RenderQueue.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <type_traits>

namespace toy {

PointCloudComponent::PointCloudComponent(Actor* owner, std::size_t maxPoints)
    : VisualComponent(owner, 20, VisualLayer::Effect3D),
      mLimit(std::min<std::size_t>(maxPoints, std::numeric_limits<int>::max() / 2))
{
}

void PointCloudComponent::SetPoints(std::span<const CloudPoint> points)
{
    mSource.reset();
    static_assert(std::is_trivially_copyable_v<CloudPoint>);
    const auto count = std::min(points.size(), mLimit);
    mVertices.resize(count * 8);
    if (count)
    {
        std::memcpy(mVertices.data(), points.data(), count * sizeof(CloudPoint));
    }
}

void PointCloudComponent::SetSource(std::weak_ptr<const PointStream> source)
{
    mVertices.clear();
    mSource = std::move(source);
}

std::size_t PointCloudComponent::Count() const
{
    if (auto source = mSource.lock())
    {
        return std::min<std::size_t>(mLimit, source->Count());
    }
    return mVertices.size() / 8;
}

void PointCloudComponent::GatherRenderItems(RenderQueue& queue)
{
    const auto count = Count();
    if (!IsVisible() || !count || GetAlphaMultiplier() <= 0.f)
    {
        return;
    }
    auto* renderer = GetOwner()->GetApp()->GetRenderer();
    RenderItem item{};
    if (auto source = mSource.lock())
    {
        // BeginFrame has recorded all updates, including multiple fixed steps.
        item.gpuInstanceVB = source->InstanceBuffer();
        item.vertexCount = 6;
    }
    else
    {
        item.geometry.ptr = renderer->UploadPointCloud(mVertices);
        if (!item.geometry.ptr)
        {
            return;
        }
        item.indexCount = 6;
    }

    item.type = RenderItemType::PointCloud;
    item.layer = GetLayer();
    item.drawOrder = GetDrawOrder();
    item.instanceCount = static_cast<int>(count);
    item.blend = BlendMode::Additive;
    item.depthWrite = false;
    item.cull = CullMode::None;
    item.pointOpacity = GetAlphaMultiplier();
    item.pipeline = renderer->GetDrawPipeline(item, "PointCloud");
    queue.Push(item);
}

} // namespace toy
