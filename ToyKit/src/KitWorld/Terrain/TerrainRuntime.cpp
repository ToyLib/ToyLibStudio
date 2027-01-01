#include "KitWorld/Terrain/TerrainRuntime.h"
#include "Asset/AssetManager.h"
#include "Asset/Material/Material.h"

namespace toy::kit {

std::shared_ptr<VertexArray> TerrainGeometry(const TerrainDesc& desc, float normalStrength)
{
    return desc.grid.Geometry(desc.repeat[0], desc.repeat[1], normalStrength);
}

std::shared_ptr<Material> TerrainSurface(AssetManager& assets, const TerrainDesc& desc)
{
    desc.Validate();
    const auto [mount,path] = assets.SplitPath(desc.texture);
    auto diffuse = assets.GetTexture(mount,path);
    if (!diffuse)
    {
        throw std::runtime_error("Cannot load texture " + desc.texture);
    }
    auto material = std::make_shared<Material>();
    material->SetDiffuseMap(diffuse);
    material->SetRepeatUV(true);
    material->SetDiffuseColor(Vector3(desc.color[0],desc.color[1],desc.color[2]));
    material->SetSpecPower(desc.shininess);
    return material;
}
} // namespace toy::kit
