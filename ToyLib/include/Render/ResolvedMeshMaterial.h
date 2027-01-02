#pragma once
#include "Asset/Material/Material.h"
#include "Render/RenderItemPayloads.h"

namespace toy
{
// map は描画中だけマテリアルから借りる。結果をコピーしてもテクスチャの寿命は延びない。
struct ResolvedMeshMaterial
{
    Vector3 baseColor{1, 1, 1};
    Vector3 overrideColor{0, 0, 0};
    Texture* map{};
    float specPower{64};
    float specularStrength{1.0f};
    float opacity{1};
    float groundParam{};
    bool toon{};
    bool overrideEnabled{};
    bool useTexture{};
    bool repeatUV{};
};

inline ResolvedMeshMaterial ResolveMeshMaterial(const Material* material)
{
    ResolvedMeshMaterial result;
    if (material)
    {
        result.repeatUV = material->RepeatUV();
        result.baseColor = material->GetDiffuseColor();
        result.specPower = material->GetSpecPower();
        result.specularStrength = material->GetSpecularStrength();
        result.map = material->GetDiffuseTextureHandle().ptr;
        result.overrideEnabled = material->GetOverrideColor();
        result.overrideColor = material->GetUniformColor();
        result.useTexture = material->WantsUseTexture() && result.map && !result.overrideEnabled;
    }
    return result;
}

inline ResolvedMeshMaterial ResolveMeshMaterial(const Material* material, const MeshPayload* payload)
{
    auto result = ResolveMeshMaterial(material);
    if (!payload)
    {
        return result;
    }
    result.toon = payload->toon;
    result.groundParam = payload->GroundShaderParam();
    if (payload->overrideColor)
    {
        result.overrideEnabled = true;
        result.overrideColor = payload->overrideColorValue;
        result.useTexture = false;
    }
    return result;
}

inline ResolvedMeshMaterial ResolveMeshMaterial(const Material* material, const SkinnedMeshPayload* payload)
{
    if (!payload)
    {
        return ResolveMeshMaterial(material);
    }
    const MeshPayload common{payload->toon, payload->overrideColor, payload->overrideColorValue};
    auto result = ResolveMeshMaterial(material, &common);
    result.opacity = payload->opacity;
    return result;
}
}
