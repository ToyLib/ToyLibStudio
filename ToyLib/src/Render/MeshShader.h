#pragma once
#include "Render/RenderItem.h"

namespace toy
{
enum class MeshShader { None, Mesh, Skinned, ShadowMesh, ShadowSkinned };

constexpr MeshShader SelectMeshShader(RenderItemType type, RenderPass pass)
{
    const bool shadow = pass == RenderPass::Shadow;
    if (type == RenderItemType::Mesh)
    {
        return shadow ? MeshShader::ShadowMesh : MeshShader::Mesh;
    }
    if (type == RenderItemType::SkinnedMesh)
    {
        return shadow ? MeshShader::ShadowSkinned : MeshShader::Skinned;
    }
    return MeshShader::None;
}

// Legacy names are also the GL program keys. GL applies raster state at draw time.
constexpr const char* MeshProgramName(MeshShader shader)
{
    switch (shader)
    {
    case MeshShader::Mesh: return "Mesh";
    case MeshShader::Skinned: return "Skinned";
    case MeshShader::ShadowMesh: return "ShadowMesh";
    case MeshShader::ShadowSkinned: return "ShadowSkinned";
    case MeshShader::None: return nullptr;
    }
    return nullptr;
}
}
