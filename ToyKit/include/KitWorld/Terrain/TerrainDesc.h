#pragma once
#include "Environment/TerrainData.h"
#include <array>
#include <string>

namespace toy::kit {

struct TerrainDesc
{
    bool operator==(const TerrainDesc&) const = default;
    TerrainData grid;
    std::string texture;
    std::array<float,3> color{1,1,1};
    std::array<float,2> repeat{20,20};
    float shininess{16};

    void Validate() const;
};

} // namespace toy::kit
