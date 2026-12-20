#pragma once

#include "LauncherWindow.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <tuple>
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

    std::vector<std::string> displayOrder;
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
            {
                if (IsGameDirectory(*it))
                {
                    return true;
                }
            }
        }
        return false;
    }

    // 未ビルドの作品も Entry.h の標準の整数宣言から表示順を取得する。
    static std::optional<int> Priority(const std::filesystem::path& entry)
    {
        std::ifstream input(entry);
        std::string line;
        while (std::getline(input, line))
        {
            auto equalPos = line.find('=');
            if (equalPos == std::string::npos)
            {
                continue;
            }
            std::istringstream row(line.substr(0, equalPos));
            std::string word;
            if (!(row >> word))
            {
                continue;
            }
            if (word == "inline")
            {
                row >> word;
            }
            if (word != "constexpr" || !(row >> word) || word != "int")
            {
                continue;
            }
            if (!(row >> word) || word != "ListPriority")
            {
                continue;
            }
            if (row >> word)
            {
                continue;
            }
            std::istringstream literal(line.substr(equalPos + 1));
            char end;
            int value;
            if (literal >> value >> end && end == ';')
            {
                return value;
            }
        }
        return {};
    }

    bool Load(const std::filesystem::path& root)
    {
        namespace fs = std::filesystem;
        games.clear();
        displayOrder.clear();
        std::map<std::string, std::optional<int>> priorities;
        sandbox.clear();
        duplicate.clear();
        file = root / "ActiveGames.txt";
        std::error_code ec;
        for (const auto& dir : {root, root.parent_path() / "Sandbox"})
        {
            if (!fs::exists(dir, ec) && !ec)
            {
                continue;
            }
            for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            {
                if (!IsGameDirectory(*it))
                {
                    continue;
                }
                const auto id = it->path().filename().string();
                if (!games.emplace(id, false).second)
                {
                    duplicate = id;
                    return false;
                }
                if (dir != root)
                {
                    sandbox.insert(id);
                }
                displayOrder.push_back(id);
                priorities.emplace(id, Priority(it->path() / "Entry.h"));
            }
            if (ec)
            {
                return false;
            }
        }
        if (games.empty())
        {
            return false;
        }
        // GameFactories.h.in と同じく Game → Sandbox、指定あり → 未指定、同順位は ID 順。
        auto key = [&](const std::string& id) {
            const auto priority = priorities.at(id);
            return std::tuple{sandbox.contains(id), !priority.has_value(), priority.value_or(0), std::string_view(id)};
        };
        std::sort(displayOrder.begin(), displayOrder.end(), [&](const auto& a, const auto& b) {
            return key(a) < key(b);
        });
        if (!fs::exists(file, ec))
        {
            return !ec;
        }

        std::ifstream input(file);
        std::string line;
        while (std::getline(input, line))
        {
            const auto start = line.find_first_not_of(" \t\r");
            if (start == std::string::npos)
            {
                continue;
            }
            const auto id = line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
            if (auto game = games.find(id); game != games.end())
            {
                game->second = true;
            }
        }
        return input.eof() && !input.bad();
    }

    struct Row
    {
        std::string id;
        int launchIndex; // 未ビルドは -1。選択を外しても現在の起動先は変えない。
        bool operator==(const Row&) const = default;
    };

    std::vector<Row> Rows(std::span<const LaunchRow> current) const
    {
        std::vector<Row> rows;
        for (const auto& id : displayOrder)
        {
            auto it = std::find_if(current.begin(), current.end(), [&](const auto& row) { return row.id == id; });
            rows.push_back({id, it == current.end() ? -1 : static_cast<int>(it - current.begin())});
        }
        // ビルド後にソースを移動・削除した作品も現在のバイナリでは起動できる。
        for (size_t i = 0; i < current.size(); ++i)
        {
            std::string id(current[i].id);
            if (!games.contains(id))
            {
                rows.push_back({id, static_cast<int>(i)});
            }
        }
        return rows;
    }

    bool Save() const
    {
        auto temp = file;
        temp += ".tmp";
        std::ofstream output(temp);
        for (const auto& [id, selected] : games)
        {
            if (selected)
            {
                output << id << '\n';
            }
        }
        output.close();
        if (!output)
        {
            return false;
        }
        std::error_code ec;
        std::filesystem::rename(temp, file, ec);
        return !ec;
    }
};
} // namespace toy::launcher
