#pragma once

#include "KitCore/DefinitionPaths.h"
#include "KitStudio/DirectorySettings.h"
#include "Utils/Log.h"

namespace game_entry {

// このリポジトリの作品と Designer で共有する保存先の規約。
inline std::filesystem::path DefinitionRoot(const std::filesystem::path& game)
{
    return game / "KitGear";
}

class ProjectSettings : public toy::kit::DirectorySettings
{
    using Path = std::filesystem::path;
    static Path FileFor(const Path& game) { return DefinitionRoot(game) / "Settings.json"; }
public:
    explicit ProjectSettings(const Path& game) : DirectorySettings(FileFor(game)) {}
    static void Create(const Path& game) { DirectorySettings::Create(FileFor(game)); }
};

class ProjectData : public toy::kit::DefinitionPaths
{
    using Path = std::filesystem::path;
    static Config Configure(const Path& game)
    {
        if (game.empty()) return {};
        Config config{DefinitionRoot(game), {}};
        try
        {
            config.directories = ProjectSettings(game).Directories();
        }
        catch (const std::exception& e)
        {
            toy::LogWarn("%s: %s (using default directories)", config.root.string().c_str(), e.what());
        }
        return config;
    }
public:
    explicit ProjectData(const Path& game) : DefinitionPaths(game, Configure(game)) {}
    static void Mount(toy::AssetManager& assets, const Path& game)
    {
        ProjectData(game).DefinitionPaths::Mount(assets);
    }
};
} // namespace game_entry
