#pragma once
#include "GearUI/Text.h"

#include "Common/Project.h"
#include "../../../Game/ProjectData.h"
#include <stdexcept>

namespace studio::config {


inline bool CanInitialize(const fs::path& game)
{
    std::error_code ec;
    return fs::is_regular_file(game / "Entry.h", ec) || fs::is_directory(game / "Assets", ec);
}

// Designer は管理中のゲームのみ、Config は未導入のゲームも一覧に出す。
inline std::vector<fs::path> Projects(const fs::path& root = {})
{
    std::vector<fs::path> managed, candidates;
    for (const auto& game : ProjectFolders(root))
    {
        std::error_code check;
        if (fs::is_directory(game_entry::DefinitionRoot(game), check))
        {
            managed.push_back(fs::absolute(game));
        }
        else if (CanInitialize(game))
        {
            candidates.push_back(fs::absolute(game));
        }
    }
    std::sort(managed.begin(), managed.end());
    std::sort(candidates.begin(), candidates.end());
    managed.insert(managed.end(), candidates.begin(), candidates.end());
    return managed;
}

inline void Initialize(const fs::path& game)
{
    const auto root = game_entry::DefinitionRoot(game);
    if (!CanInitialize(game) || !fs::create_directory(root))
    {
        throw std::runtime_error(toy::kit::gear::Tr("Cannot create KitGear. Reload the project."));
    }
    // Git でも空の KitGear が残るよう、標準設定を明示する。
    toy::kit::CreateDirectorySettings(game_entry::SettingsFile(game));
    std::error_code ec;
    const toy::kit::DefinitionPaths paths(game, {root, {}});
    if (!paths.EnsureDirectories(ec))
    {
        throw fs::filesystem_error("KitGear", root, ec);
    }
}
}
