#pragma once

#include "LauncherWindow.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace toy::launcher
{
// 起動できる行とは別に、未ビルドの作品もソースから列挙する。
struct ActiveGames
{
    std::filesystem::path file;
    std::map<std::string, bool> games;

    std::set<std::string> sandbox;
    std::string duplicate;

    static bool IsGameDirectory(const std::filesystem::directory_entry& item)
    {
        std::error_code ec;
        return item.is_directory(ec) && std::filesystem::is_regular_file(item.path() / "Entry.h", ec);
    }

    // root は Game ディレクトリ。Sandbox にしか作品がない場合も次回ビルドの一覧を利用できる。
    static bool HasSource(const std::filesystem::path& root)
    {
        namespace fs = std::filesystem;
        for (const auto& dir : {root, root.parent_path() / "Sandbox"})
        {
            std::error_code ec;
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
                if (IsGameDirectory(*it)) return true;
        }
        return false;
    }

    bool Load(const std::filesystem::path& root)
    {
        namespace fs = std::filesystem;
        games.clear();
        sandbox.clear();
        duplicate.clear();
        file = root / "ActiveGames.txt";
        std::error_code ec;
        for (const auto& dir : {root, root.parent_path() / "Sandbox"})
        {
            if (!fs::exists(dir, ec) && !ec) continue;
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            {
                if (!IsGameDirectory(*it)) continue;
                const auto id = it->path().filename().string();
                if (!games.emplace(id, false).second)
                {
                    duplicate = id;
                    return false;
                }
                if (dir != root) sandbox.insert(id);
            }
            if (ec) return false;
        }
        if (games.empty()) return false;
        if (!fs::exists(file, ec)) return !ec;

        std::ifstream input(file);
        std::string line;
        while (std::getline(input, line))
        {
            const auto start = line.find_first_not_of(" \t\r");
            if (start == std::string::npos) continue;
            const auto id = line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
            if (auto game = games.find(id); game != games.end()) game->second = true;
        }
        return input.eof() && !input.bad();
    }

    std::vector<std::string> Pending(std::span<const LaunchRow> current) const
    {
        std::vector<std::string> pending;
        for (const auto& [id, selected] : games)
        {
            if (selected && std::none_of(current.begin(), current.end(),
                                         [&](const auto& row) { return row.id == id; }))
                pending.push_back(id);
        }
        return pending;
    }

    bool Save() const
    {
        auto temp = file;
        temp += ".tmp";
        std::ofstream output(temp);
        for (const auto& [id, selected] : games)
            if (selected) output << id << '\n';
        output.close();
        if (!output) return false;
        std::error_code ec;
        std::filesystem::rename(temp, file, ec);
        return !ec;
    }
};
} // namespace toy::launcher
