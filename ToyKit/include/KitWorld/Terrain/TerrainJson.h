#pragma once
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Terrain/TerrainDesc.h"
#include <filesystem>
#include <vector>

namespace toy::kit {
class DefinitionPaths;

// 読み込み時のファイル対。更新時は両方が一致する場合だけ保存する。
class TerrainSource
{
    std::filesystem::path file;
    std::string json, height;
    friend TerrainDesc ReadTerrain(const DefinitionPaths& paths, const std::filesystem::path&, TerrainSource*);
    friend TerrainSource SaveTerrain(const DefinitionPaths& paths, const std::filesystem::path&, const TerrainDesc&, const TerrainSource*);
};

std::vector<std::string> ListTerrains(const DefinitionPaths& paths);
TerrainDesc ReadTerrain(const DefinitionPaths& paths, const std::filesystem::path& file, TerrainSource* source = nullptr);
TerrainSource SaveTerrain(const DefinitionPaths& paths, const std::filesystem::path& file, const TerrainDesc& desc,
                          const TerrainSource* original = nullptr);

} // namespace toy::kit
