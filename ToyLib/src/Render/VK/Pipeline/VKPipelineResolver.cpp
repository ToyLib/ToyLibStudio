#include "../../MeshShader.h"
#include "VKMeshPipelineNames.h"
#include "VKPipelineResolver.h"
#include "Render/VK/Pipeline/VKPipelineLibrary.h"

namespace toy::VKPipelineResolver {

// 描画先のパスを優先する。同じメッシュでも影生成時は深度用のパイプラインを選ぶ。
const char* SelectName(const RenderItem& item, RenderPass pass)
{
    const bool ccw = item.frontFace == FrontFace::CCW;
    const bool additive = item.blend == BlendMode::Additive;
    switch (SelectMeshShader(item.type, pass))
    {
    case MeshShader::ShadowMesh: return vkmesh::ShadowMesh;
    case MeshShader::ShadowSkinned: return vkmesh::ShadowSkinned;
    case MeshShader::Mesh:
        if (item.cull == CullMode::None)
        {
            return vkmesh::MeshNoCull;
        }
        return ccw ? vkmesh::Mesh : vkmesh::MeshCW;
    case MeshShader::Skinned:
        if (additive && !item.depthWrite)
        {
            return vkmesh::Add;
        }
        if (item.blend == BlendMode::Alpha)
        {
            return ccw ? vkmesh::Alpha : vkmesh::AlphaCW;
        }
        return ccw ? vkmesh::Skinned : vkmesh::SkinnedCW;
    case MeshShader::None: break;
    }
    if (pass == RenderPass::Shadow)
    {
        return nullptr;
    }
    switch (item.type)
    {
    case RenderItemType::Mesh:
    case RenderItemType::SkinnedMesh:
        return nullptr; // handled above
    case RenderItemType::Sprite:
        return additive ? "Sprite_Add" : "Sprite";
    case RenderItemType::UnlitMesh:
        if (item.cull == CullMode::Back)
        {
            return item.depthWrite ? "UnlitMesh_CullBack_DepthWrite" : "UnlitMesh_CullBack";
        }
        return item.depthWrite ? "UnlitMesh_DepthWrite" : "UnlitQuad";
    case RenderItemType::UnlitQuad:
        if (item.depthWrite && item.blend == BlendMode::Opaque)
        {
            return "UnlitQuad_Mask";
        }
        return additive ? "UnlitQuad_Add" : "UnlitQuad";
    case RenderItemType::Ocean:
        return "Ocean";
    case RenderItemType::SkyDome:
        return "SkyDome";
    case RenderItemType::Overlay:
        return additive ? "WeatherOverlayAdd" : "WeatherOverlay";
    case RenderItemType::Surface:
        return "RenderSurface";
    case RenderItemType::Debug:
        return item.depthWrite ? "UnlitWire" : "UnlitWire_NoDepthWrite";
    case RenderItemType::PointCloud:
        return "PointCloud";
    case RenderItemType::Particle:
        return additive ? "Particle" : "Particle_Alpha";
    }
    return nullptr;
}

VKResolvedPipeline Resolve(const VKPipelineLibrary& library, const RenderItem& item, RenderPass pass)
{
    const char* name = SelectName(item, pass);
    if (!name)
    {
        return {};
    }

    auto* pipe = library.Get(name);
    if (pipe && pipe->IsValid())
    {
        return {name, pipe};
    }

    // 通常描画のスキンメッシュだけは基本パイプラインで代替できる。
    if (pass != RenderPass::Shadow && item.type == RenderItemType::SkinnedMesh)
    {
        name = vkmesh::Skinned;
        pipe = library.Get(name);
        if (pipe && pipe->IsValid())
        {
            return {name, pipe};
        }
    }
    return {};
}

} // namespace toy::VKPipelineResolver
