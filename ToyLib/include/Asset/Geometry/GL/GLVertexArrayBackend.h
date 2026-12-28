#pragma once

#include "Asset/Geometry/IVertexArrayBackend.h"
#include <array>
#include <cstdint>

namespace toy {

//-------------------------------------------
// GLVertexArrayBackend
// VertexArray が使う OpenGL の頂点配列と頂点・インデックスバッファを管理する。
// 頂点形式に応じたコンストラクタで属性の配置を決める。
//-------------------------------------------
class GLVertexArrayBackend final : public IVertexArrayBackend
{
public:
    // Sprite (8float interleaved)
    GLVertexArrayBackend(const float* verts,
                         unsigned int numVerts,
                         const unsigned int* indices,
                         unsigned int numIndices);

    // Mesh (pos/norm/uv)
    GLVertexArrayBackend(unsigned int numVerts,
                         const float* verts,
                         const float* norms,
                         const float* uvs,
                         unsigned int numIndices,
                         const unsigned int* indices);

    // Skinned mesh (pos/norm/uv + boneids + weights)
    GLVertexArrayBackend(unsigned int numVerts,
                         const float* verts,
                         const float* norms,
                         const float* uvs,
                         const unsigned int* boneids,
                         const float* weights,
                         unsigned int numIndices,
                         const unsigned int* indices);

    // Vec2-only (fullscreen etc.)
    GLVertexArrayBackend(const float* verts,
                         unsigned int numVerts,
                         const unsigned int* indices,
                         unsigned int numIndices,
                         bool isVec2Only);

    void ConfigurePointInstances();
    ~GLVertexArrayBackend() override;

    void Bind() override;
    void Unload() override;
    bool UploadStream(std::span<const float> vertices, std::span<const unsigned int> indices,
                      unsigned int pointCapacity) override;
    
private:
    void ResetIds();

private:
    unsigned int mVAO{};
    unsigned int mEBO{};

    // 最大 5 本：pos, normal, uv, boneID, weight
    std::array<unsigned int, 5> mVBO{{0,0,0,0,0}};
    unsigned int mNumVBO{};

};

} // namespace toy
