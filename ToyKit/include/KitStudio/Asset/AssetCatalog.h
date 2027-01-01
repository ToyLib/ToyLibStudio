#pragma once
#include "KitCore/Project/DefinitionPaths.h"

namespace toy::kit::assets {
inline constexpr const char* folders[]{"Items", "Objects", "Particles", "Projectiles", "Characters", "Terrain"};

inline std::string Folder(const std::filesystem::path& path)
{
    if (path != path.lexically_normal() || path.is_absolute())
    {
        return {};
    }
    for (auto name : folders)
    {
        const auto relative = path.lexically_relative(toy::kit::DefinitionPaths::Folder(name));
        if (relative.empty() || *relative.begin() == ".." || relative.extension() != ".json")
        {
            continue;
        }
        const std::string_view kind(name);
        if ((kind == "Items" || kind == "Characters" || kind == "Projectiles") && relative.has_parent_path())
        {
            continue;
        }
        if (kind == "Terrain" && toy::kit::DefinitionPaths::TerrainId(relative).empty())
        {
            continue;
        }
        return name;
    }
    return {};
}

inline std::vector<std::string> Definitions(const DefinitionPaths& paths, const char* folder)
{
    auto files = paths.Files(folder, {".json"});
    std::erase_if(files, [&](const auto& file) { return Folder(file) != folder; });
    return files;
}

enum class Kind { Folder, Image, Model, Audio, Definition, Other };
enum class DefinitionKind { Other, Flow, Asset, Layout };

struct AssetCatalog
{
    using Path = std::filesystem::path;
    struct Entry { Path file; Kind kind; };
    static std::vector<Entry> Scan(const Path& directory);
    static DefinitionKind Classify(const Path& logical);
};
}
