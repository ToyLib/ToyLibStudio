#pragma once

#include "Utils/MathUtil.h"
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace toy {

class VertexArray;

//=============================================================================
// GeometryStreamPool
//  折れ線・点群の頂点・インデックス用バッファをフレームごとに保持する。
//  同じフレーム内では順に別のバッファを割り当て、次に同じスロットを使うときに再利用する。
//=============================================================================
class GeometryStreamPool
{
public:
    GeometryStreamPool();
    ~GeometryStreamPool();

    // GPU がこのスロットの使用を終えてから呼ぶ。
    void BeginFrame(std::size_t frameIndex);
    void Clear();
    VertexArray* UploadPoints(std::span<const float> instances);
    VertexArray* Upload(std::span<const Vector3> points, bool closed);

private:
    VertexArray* UploadStream(std::span<const float> data, std::span<const unsigned> indices,
                              bool instanced);
    struct Buffer
    {
        std::unique_ptr<VertexArray> geometry;
        bool instanced{};
        unsigned int pointCapacity{};
    };
    std::vector<std::vector<Buffer>> mFrames;
    std::size_t mFrameIndex{};
    std::size_t mCursor{};
    std::vector<float> mVertices;
    std::vector<unsigned int> mIndices;
};

} // namespace toy
