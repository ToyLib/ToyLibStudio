#pragma once

#include "../../../Game/ProjectData.h"
#include "Utils/Log.h"
#include <memory>

namespace toy::kit { class EventRegistry; namespace gear { class EventCatalog; } }

namespace studio {
namespace fs = std::filesystem;

struct Project
{
    fs::path game;
    toy::kit::DefinitionPaths paths{game_entry::ProjectData(game)};
    mutable std::shared_ptr<toy::kit::gear::EventCatalog> events;
    std::shared_ptr<toy::kit::gear::EventCatalog> Events() const;
    const toy::kit::EventRegistry& CurrentEvents() const;
    void Mount(toy::AssetManager& assets) const { paths.Mount(assets); }
    const toy::kit::DefinitionPaths& Paths() const { return paths; }
    fs::path Scenarios() const { return paths.Directory(toy::kit::DefinitionPaths::Scenarios); }
    fs::path Characters() const { return Paths().Directory(toy::kit::DefinitionPaths::Characters); }
};

inline std::string Utf8(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

// 明示指定時はテストや外部プロジェクト用の単一ディレクトリに限定する。
inline std::vector<fs::path> ProjectFolders(const fs::path& root)
{
    std::vector<fs::path> folders;
    const auto collect = [&](const fs::path& dir) {
        std::error_code ec;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->is_directory(ec))
            {
                folders.push_back(it->path());
            }
        }
    };
    if (root.empty())
    {
        collect("Game");
        collect("Sandbox");
    }
    else
    {
        collect(root);
    }
    return folders;
}

// 全 Designer は KitGear 管理中のゲームだけを列挙する。導入操作は Gear Config が担当。
inline std::vector<fs::path> FindGames(const fs::path& root = {})
{
    std::vector<fs::path> games;
    for (const auto& game : ProjectFolders(root))
    {
        try
        {
            if (Project{game}.Paths().Enabled()) games.push_back(fs::absolute(game));
        }
        catch (const std::exception& e)
        {
            toy::LogError("%s: %s", game_entry::SettingsFile(game).string().c_str(), e.what());
        }
    }
    std::sort(games.begin(), games.end());
    return games;
}

} // namespace studio
