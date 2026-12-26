#pragma once
#include "KitTerrain/TerrainJson.h"

namespace toy::kit {

class TerrainDocument
{
public:
    TerrainDesc desc;

    static TerrainDocument Open(const std::filesystem::path& file)
    {
        TerrainDocument document;
        document.desc = ReadTerrain(file, &document.source);
        return document;
    }

    void Save(const std::filesystem::path& file)
    {
        source = SaveTerrain(file, desc, &source);
    }

    void SaveAs(const std::filesystem::path& file)
    {
        source = SaveTerrain(file, desc);
    }

private:
    TerrainSource source;
};

} // namespace toy::kit
