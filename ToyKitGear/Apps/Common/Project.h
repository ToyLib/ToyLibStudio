#pragma once

#include "../../../Game/ProjectData.h"
#include "KitStudio/EventCatalog.h"
#include "Utils/Log.h"
#include <map>
#include <memory>


namespace studio {
namespace fs = std::filesystem;

struct Project
{
    Project() = default;
    explicit Project(const fs::path& path) : game(path) {}
    fs::path game;
    std::shared_ptr<toy::kit::EventCatalog> Events() const { return events; }
    const toy::kit::EventRegistry& CurrentEvents() const { return events->Refresh(); }
    void Mount(toy::AssetManager& assets) const { paths.Mount(assets); }
    const toy::kit::DefinitionPaths& Paths() const { return paths; }
    fs::path Scenarios() const { return paths.Directory(toy::kit::DefinitionPaths::Scenarios); }
    fs::path Characters() const { return paths.Directory(toy::kit::DefinitionPaths::Characters); }

private:
    toy::kit::DefinitionPaths paths{game_entry::ProjectData(game)};
    std::shared_ptr<toy::kit::EventCatalog> events{std::make_shared<toy::kit::EventCatalog>(paths)};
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

// 一覧、編集中のタブ、プレビューはツールを閉じるまで同じ配置設定を使う。
class Projects
{
    std::map<fs::path, Project> entries;
public:
    const Project& Get(const fs::path& game)
    {
        auto key = fs::absolute(game).lexically_normal();
        if (!key.has_filename())
        {
            key = key.parent_path();
        }
        return entries.try_emplace(key, key).first->second;
    }

    std::vector<fs::path> FindGames(const fs::path& root = {})
    {
        std::vector<fs::path> games;
        for (const auto& game : ProjectFolders(root))
        {
            try
            {
                if (!fs::is_directory(game_entry::DefinitionRoot(game)))
                {
                    continue;
                }
                const auto& project = Get(game);
                if (project.Paths().Enabled())
                {
                    games.push_back(project.game);
                }
            }
            catch (const std::exception& e)
            {
                toy::LogError("%s: %s", game_entry::SettingsFile(game).string().c_str(), e.what());
            }
        }
        std::sort(games.begin(), games.end());
        return games;
    }
};

} // namespace studio
