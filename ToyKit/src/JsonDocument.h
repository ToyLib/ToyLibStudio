#pragma once

#include "Utils/JsonHelper.h"
#include <fstream>
#include <string_view>

namespace toy::kit::detail {

// シーン設定は JSON の内容、HUD は読み込み時の原文で外部変更を検出する。
enum class SourceComparison { Json, Text };

inline bool ReplaceJsonIfUnchanged(const std::filesystem::path& path, std::string_view expected,
                                   const nlohmann::json& data, SourceComparison comparison = SourceComparison::Json)
{
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
        return false;
    }
    if (comparison == SourceComparison::Text)
    {
        const std::string source(std::istreambuf_iterator<char>(input), {});
        if (source != expected)
        {
            return false;
        }
    }
    else
    {
        const auto current = nlohmann::json::parse(input, nullptr, false);
        if (current.is_discarded() || current.dump() != expected)
        {
            return false;
        }
    }
    input.close();
    return JsonHelper::ReplaceWithBackup(path, data);
}

} // namespace toy::kit::detail
