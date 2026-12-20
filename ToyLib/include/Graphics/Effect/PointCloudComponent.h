#pragma once

#include "Graphics/VisualComponent.h"
#include <cstddef>
#include <span>
#include <vector>

namespace toy {

// World position, diameter in logical screen pixels, linear RGB, opacity.
struct CloudPoint
{
    Vector3 position{};
    float size = 4.f;
    Vector3 color{1.f, 1.f, 1.f};
    float opacity = 1.f;
};
static_assert(sizeof(CloudPoint) == 32 && offsetof(CloudPoint, size) == 12 &&
              offsetof(CloudPoint, color) == 16 && offsetof(CloudPoint, opacity) == 28);

// PointCloud borrows the current instance stream, never its storage or the simulation.
class PointStream
{
public:
    virtual ~PointStream() = default;
    virtual uint32_t Count() const = 0;
    virtual uint64_t InstanceBuffer() const = 0;
};

// 点群データを描画キューへ渡し、CPU と GPU のどちらから点を供給するかを管理する。
class PointCloudComponent final : public VisualComponent
{
public:
    PointCloudComponent(Actor* owner, std::size_t maxPoints);
    void SetPoints(std::span<const CloudPoint> points);
    void SetSource(std::weak_ptr<const PointStream> source);
    std::size_t Count() const;
    void GatherRenderItems(RenderQueue& queue) override;

private:
    std::weak_ptr<const PointStream> mSource;
    std::size_t mLimit;
    std::vector<float> mVertices;
};

} // namespace toy
