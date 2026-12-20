#pragma once

#include "KitStudio/StudioPaths.h"

namespace studio {
namespace fs = std::filesystem;

struct Project
{
    fs::path game;
    toy::kit::StudioPaths paths{game};
    void Mount(toy::AssetManager& assets) const { toy::kit::StudioPaths::MountProject(assets, game); }
    const toy::kit::StudioPaths& Paths() const { return paths; }
    fs::path Scenarios() const { return paths.Directory(toy::kit::StudioPaths::Scenarios); }
    fs::path Characters() const { return Paths().Directory(toy::kit::StudioPaths::Characters); }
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

// 全 Designer は Studio 管理中のゲームだけを列挙する。導入操作は Studio Config が担当。
inline std::vector<fs::path> FindGames(const fs::path& root = {})
{
    std::vector<fs::path> games;
    for (const auto& game : ProjectFolders(root))
    {
        if (Project{game}.Paths().Enabled())
        {
            games.push_back(fs::absolute(game));
        }
    }
    std::sort(games.begin(), games.end());
    return games;
}

} // namespace studio
