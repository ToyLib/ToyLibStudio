#pragma once

#include "KitCore/DefinitionPaths.h"
#include "KitStudio/DirectorySettingsJson.h"
#include "Utils/Log.h"

namespace game_entry {

// このリポジトリの作品と Designer で共有する保存先の規約。
inline std::filesystem::path DefinitionRoot(const std::filesystem::path& game)
{
    return game / "KitGear";
}

inline std::filesystem::path SettingsFile(const std::filesystem::path& game)
{
    return DefinitionRoot(game) / "Settings.json";
}

// 書き込みと検証では設定エラーを呼び出し側に返す。
inline toy::kit::DefinitionPaths::Config ProjectConfig(const std::filesystem::path& game)
{
    const auto root = DefinitionRoot(game);
    return {root, toy::kit::LoadDirectorySettings(SettingsFile(game)).Directories(root)};
}

// 定義フォルダーを使わない作品も C++ の公開 API を作品直下に出力できる。
inline toy::kit::DefinitionPaths CatalogPaths(const std::filesystem::path& game,
                                               const std::filesystem::path& outputGame = {})
{
    using Paths = toy::kit::DefinitionPaths;
    Paths::Config config{game, {}};
    if (std::filesystem::exists(DefinitionRoot(game)))
    {
        if (!std::filesystem::is_directory(DefinitionRoot(game)))
            throw std::invalid_argument("Invalid definition root: " + DefinitionRoot(game).string());
        config = ProjectConfig(game);
    }
    // ビルド先が空でも、入力側で確定した配置規約で生成物だけを振り分ける。
    if (!outputGame.empty())
    {
        const auto root = config.root == game ? outputGame : DefinitionRoot(outputGame);
        config.directories[Paths::Generated] = std::filesystem::absolute(root) / Paths::Generated;
    }
    return {game, std::move(config)};
}

class ProjectData : public toy::kit::DefinitionPaths
{
    using Path = std::filesystem::path;
    static Config Configure(const Path& game)
    {
        if (game.empty()) return {};
        try
        {
            return ProjectConfig(game);
        }
        catch (const std::exception& e)
        {
            toy::LogWarn("%s: %s (using default directories)", DefinitionRoot(game).string().c_str(), e.what());
        }
        return {DefinitionRoot(game), {}};
    }
public:
    explicit ProjectData(const Path& game) : DefinitionPaths(game, Configure(game)) {}
    static void Mount(toy::AssetManager& assets, const Path& game)
    {
        ProjectData(game).DefinitionPaths::Mount(assets);
    }
};
} // namespace game_entry
