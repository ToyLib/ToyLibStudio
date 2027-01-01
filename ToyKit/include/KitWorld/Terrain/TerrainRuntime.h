#pragma once
#include "KitWorld/Terrain/TerrainDesc.h"
#include <memory>

namespace toy { class AssetManager; class Material; }

namespace toy::kit {

std::shared_ptr<VertexArray> TerrainGeometry(const TerrainDesc& desc, float normalStrength = 1.f);
std::shared_ptr<Material> TerrainSurface(AssetManager& assets, const TerrainDesc& desc);

} // namespace toy::kit
