#include "RenderResourceFactory.h"
#include "Render/RenderBackendState.h"
#include "Asset/Geometry/VK/VKVertexArrayBackend.h"
#include "Graphics/Effect/VKParticleBackend.h"
#include "Render/VK/VKTextureGPU.h"

#if TOY_ENABLE_OPENGL
#include "Asset/Geometry/GL/GLVertexArrayBackend.h"
#include "Graphics/Effect/GLParticleBackend.h"
#include "Render/GL/GLTextureGPU.h"
#endif

namespace toy::render {
namespace {
template<class... Args>
std::unique_ptr<IVertexArrayBackend> CreateGeometry(Args... args)
{
    const auto& backend = RenderBackendState::Get();
#if TOY_ENABLE_OPENGL
    if (backend.IsGL())
    {
        return std::make_unique<GLVertexArrayBackend>(args...);
    }
#endif
    if (backend.IsVK())
    {
        return std::make_unique<VKVertexArrayBackend>(args...);
    }
    return nullptr;
}
} // namespace

std::unique_ptr<ITextureGPU> CreateTextureGPU()
{
    const auto& backend = RenderBackendState::Get();
#if TOY_ENABLE_OPENGL
    if (backend.IsGL())
    {
        return std::make_unique<GLTextureGPU>();
    }
#endif
    if (backend.IsVK())
    {
        return std::make_unique<VKTextureGPU>();
    }
    return nullptr;
}

std::unique_ptr<IParticleBackend> CreateParticleBackend(Actor* owner)
{
    const auto& backend = RenderBackendState::Get();
#if TOY_ENABLE_OPENGL
    if (backend.IsGL())
    {
        return std::make_unique<GLParticleBackend>(owner);
    }
#endif
    if (backend.IsVK())
    {
        return std::make_unique<VKParticleBackend>(owner);
    }
    return nullptr;
}

std::unique_ptr<IVertexArrayBackend> CreateMesh(
    unsigned count, const float* positions, const float* normals, const float* uvs,
    unsigned indexCount, const unsigned* indices)
{
    return CreateGeometry(count, positions, normals, uvs, indexCount, indices);
}

std::unique_ptr<IVertexArrayBackend> CreateSkinnedMesh(
    unsigned count, const float* positions, const float* normals, const float* uvs,
    const unsigned* boneIds, const float* weights, unsigned indexCount, const unsigned* indices)
{
    return CreateGeometry(count, positions, normals, uvs, boneIds, weights, indexCount, indices);
}

std::unique_ptr<IVertexArrayBackend> CreateInterleaved(
    const float* vertices, unsigned count, const unsigned* indices, unsigned indexCount)
{
    return CreateGeometry(vertices, count, indices, indexCount);
}

std::unique_ptr<IVertexArrayBackend> CreatePositions2D(
    const float* vertices, unsigned count, const unsigned* indices, unsigned indexCount)
{
    return CreateGeometry(vertices, count, indices, indexCount, true);
}

std::unique_ptr<IVertexArrayBackend> CreatePointStream(unsigned capacity, bool instanced)
{
    const unsigned indexCapacity = 2 * capacity;
    const auto& backend = RenderBackendState::Get();
#if TOY_ENABLE_OPENGL
    if (backend.IsGL())
    {
        auto stream = std::make_unique<GLVertexArrayBackend>(nullptr, capacity, nullptr, indexCapacity);
        if (instanced)
        {
            stream->ConfigurePointInstances();
        }
        return stream;
    }
#endif
    if (backend.IsVK())
    {
        return std::make_unique<VKVertexArrayBackend>(capacity, indexCapacity);
    }
    return nullptr;
}
} // namespace toy::render
