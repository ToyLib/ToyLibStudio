#pragma once

#include "KitStudio/WriteLock.h"
#include "Utils/JsonHelper.h"
#include <fstream>
#include <string_view>

namespace toy::kit::detail {

// 新規作成は排他的に行う。更新時は読み込みと同じ方法で比較してからバックアップする。
template<class Matches>
bool SaveJson(const std::filesystem::path& path, const nlohmann::json& data,
              bool create, Matches matches, bool changed = true)
{
    std::shared_ptr<WriteLock> lock;
    try { lock = WriteLock::Acquire(); }
    catch (const std::runtime_error&) { return false; }
    // Lua 等の関連ファイルだけが変わった場合も、定義の保存中は更新を拒否する。
    auto temporary = path;
    temporary += ".tmp";
    if (std::filesystem::is_symlink(path) || std::filesystem::exists(temporary)) return false;
    if (create) return changed && JsonHelper::CreateNewFile(path, data);
    if (!std::filesystem::is_regular_file(path) || !matches()) return false;
    return !changed || JsonHelper::ReplaceWithBackup(path, data);
}

// JSON の数値比較では 3 と 3.0 が等しい。イベントの Integer / Number を区別し、
// キー順やインデントだけの差は無視する。
inline bool SameJson(const nlohmann::json& a, const nlohmann::json& b)
{
    return a.dump() == b.dump();
}

// original がなければ新規。保存対象に含まれない実行時の値は比較から除く。
template<class T, class Read, class Encode>
void SaveDefinition(const std::filesystem::path& file, const nlohmann::json& json,
                    const T* original, Read read, Encode encode)
{
    const auto expected = original ? encode(*original) : nlohmann::json{};
    if (!SaveJson(file, json, !original, [&] { return SameJson(encode(read(file)), expected); },
                  !original || !SameJson(json, expected)))
        throw std::runtime_error("Cannot save. Check for external changes: " + file.string());
}

// 原文を保持する HUD と地形は、空白・改行だけの外部編集も検出する。
inline bool SaveJsonFromText(const std::filesystem::path& path, const nlohmann::json& data,
                             std::string_view source)
{
    return SaveJson(path, data, source.empty(), [&] {
        std::ifstream input(path, std::ios::binary);
        return input && std::string(std::istreambuf_iterator<char>(input), {}) == source;
    });
}

inline bool SaveJson(const std::filesystem::path& path, const nlohmann::json& data,
                     std::string_view source = {})
{
    return SaveJson(path, data, source.empty(), [&] {
        std::ifstream input(path, std::ios::binary);
        if (!input) return false;
        const auto current = nlohmann::json::parse(input, nullptr, false);
        return !current.is_discarded() && current == nlohmann::json::parse(source, nullptr, false);
    });
}
} // namespace toy::kit::detail
