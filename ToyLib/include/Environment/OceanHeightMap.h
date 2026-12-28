#pragma once

#include "Asset/Geometry/Polygon.h"
#include "Asset/Material/Texture.h"
#include <span>
#include <vector>

namespace toy {

// 海面の高さに依存しない、静的な地形のワールド XZ → Y マップ。
struct OceanHeightMap
{
    static constexpr int Resolution{512};
    Vector2 origin, extent;
    float minHeight{}, heightRange{};
    std::shared_ptr<Texture> texture;

    // RG に上位・下位バイト、B に地形の有無を格納。行は +Z 順。
    static std::shared_ptr<OceanHeightMap> Create(std::span<const Polygon> triangles);
    static bool Rasterize(std::span<const Polygon> triangles, OceanHeightMap& map,
                          std::vector<Rgba8>& pixels);
};

} // namespace toy
