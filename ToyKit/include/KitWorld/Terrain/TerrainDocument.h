#pragma once
#include "KitWorld/Terrain/TerrainJson.h"

namespace toy::kit {

class TerrainDocument
{
public:
    TerrainDesc desc;

    static TerrainDocument Open(const DefinitionPaths& paths, const std::filesystem::path& file)
    {
        TerrainDocument document;
        document.desc = ReadTerrain(paths, file, &document.source);
        return document;
    }

    void Save(const DefinitionPaths& paths, const std::filesystem::path& file)
    {
        source = SaveTerrain(paths, file, desc, &source);
    }

    void SaveAs(const DefinitionPaths& paths, const std::filesystem::path& file)
    {
        source = SaveTerrain(paths, file, desc);
    }

private:
    TerrainSource source;
};

} // namespace toy::kit
