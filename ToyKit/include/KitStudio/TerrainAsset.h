#pragma once

#include "Asset/Material/Material.h"
#include "Environment/TerrainData.h"
#include "KitCore/DefinitionPaths.h"
#include <array>

namespace toy::kit {

struct TerrainAsset
{
    bool operator==(const TerrainAsset&) const = default;
    TerrainData grid;
    std::string texture;
    std::array<float,3> color{1,1,1};
    std::array<float,2> repeat{20,20};
    float shininess{16};

    static TerrainAsset Load(const std::filesystem::path& file);
    void Save(const std::filesystem::path& file, bool overwrite);
    std::shared_ptr<Material> Surface(AssetManager& assets) const;
    std::shared_ptr<VertexArray> Geometry() const { return grid.Geometry(repeat[0],repeat[1]); }
    static std::vector<std::string> List(const DefinitionPaths& paths);
private:
    std::string originalJson, originalHeight;
    std::filesystem::path source;
    void Validate() const;
};
} // namespace toy::kit
