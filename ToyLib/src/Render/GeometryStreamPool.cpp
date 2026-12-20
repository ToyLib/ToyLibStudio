#include "Render/GeometryStreamPool.h"
#include "Asset/Geometry/VertexArray.h"

#include <algorithm>
#include <bit>
#include <limits>

namespace toy {

GeometryStreamPool::GeometryStreamPool() = default;
GeometryStreamPool::~GeometryStreamPool() = default;

void GeometryStreamPool::BeginFrame(std::size_t frameIndex)
{
    mFrameIndex = frameIndex;
    mCursor = 0;
}

void GeometryStreamPool::Clear()
{
    mFrames.clear();
    mFrameIndex = 0;
    mCursor = 0;
}

VertexArray* GeometryStreamPool::Upload(std::span<const Vector3> points, bool closed)
{
    // 線分ごとに両端のインデックスを使う。閉じた折れ線でも要素数が int に収まるようにする。
    constexpr auto maxPoints = static_cast<std::size_t>(std::numeric_limits<int>::max() / 2);
    if (points.size() < 2 || points.size() > maxPoints)
    {
        return nullptr;
    }

    mVertices.clear();
    mVertices.reserve(points.size() * 8);
    mIndices.clear();
    mIndices.reserve(points.size() * 2);
    for (const Vector3& point : points)
    {
        mVertices.insert(mVertices.end(), {point.x, point.y, point.z, 0, 1, 0, 0, 0});
    }

    const auto pointCount = static_cast<unsigned int>(points.size());
    for (unsigned int i = 1; i < pointCount; ++i)
    {
        mIndices.push_back(i - 1);
        mIndices.push_back(i);
    }
    if (closed && pointCount > 2)
    {
        mIndices.push_back(pointCount - 1);
        mIndices.push_back(0);
    }

    return UploadStream(mVertices, mIndices, false);
}

VertexArray* GeometryStreamPool::UploadPoints(std::span<const float> instances)
{
    static constexpr unsigned quad[] = {0, 1, 2, 2, 1, 3};
    if (instances.empty() || instances.size() % 8 ||
        instances.size() / 8 > std::numeric_limits<int>::max() / 2)
    {
        return nullptr;
    }
    return UploadStream(instances, quad, true);
}

VertexArray* GeometryStreamPool::UploadStream(std::span<const float> data,
                                             std::span<const unsigned> indices, bool instanced)
{
    const auto pointCount = static_cast<unsigned>(data.size() / 8);
    if (mFrameIndex >= mFrames.size())
    {
        mFrames.resize(mFrameIndex + 1);
    }
    auto& buffers = mFrames[mFrameIndex];
    if (mCursor == buffers.size())
    {
        buffers.emplace_back();
    }
    auto& buffer = buffers[mCursor];
    if (!buffer.geometry || pointCount > buffer.pointCapacity || buffer.instanced != instanced)
    {
        buffer.instanced = instanced;
        buffer.pointCapacity = std::bit_ceil(instanced ? std::max(4u, pointCount) : pointCount);
        buffer.geometry = std::make_unique<VertexArray>(buffer.pointCapacity, instanced);
    }
    if (!buffer.geometry->UploadStream(data, indices))
    {
        buffer.geometry.reset();
        return nullptr;
    }
    ++mCursor;
    return buffer.geometry.get();
}

} // namespace toy
