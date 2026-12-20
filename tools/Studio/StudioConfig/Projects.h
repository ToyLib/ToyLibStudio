#pragma once

#include "Common/Project.h"
#include "Utils/JsonHelper.h"
#include <stdexcept>

namespace studio::config {
using toy::kit::StudioPaths;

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
        if (fs::is_directory(game / StudioPaths::Root, check))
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
    const auto root = game / StudioPaths::Root;
    if (!CanInitialize(game) || !fs::create_directory(root))
    {
        throw std::runtime_error("新規作成できません。プロジェクトを再読み込みしてください。");
    }
    // Git でも空の Studio が残るよう、標準設定を明示する。
    if (!JsonHelper::CreateNewFile(root / "Settings.json", {{"directories", nlohmann::json::object()}}))
    {
        throw std::runtime_error("Studio を作成しましたが、Settings.json を保存できませんでした。");
    }
    std::error_code ec;
    if (!StudioPaths(game).EnsureDirectories(ec))
    {
        throw fs::filesystem_error("Studio", root, ec);
    }
}
}
