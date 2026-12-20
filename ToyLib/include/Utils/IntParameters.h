#pragma once

#include <initializer_list>
#include <map>
#include <optional>
#include <string>

namespace toy {

// キーの意味は作品側が決める。未指定と 0 を区別し、編集・保存順を安定させる。
struct IntParameters
{
    using Values = std::map<std::string, int>;
    Values values;

    IntParameters() = default;
    IntParameters(std::initializer_list<Values::value_type> entries) : values(entries) {}

    std::optional<int> GetInt(const std::string& key) const
    {
        const auto it = values.find(key);
        if (it == values.end())
        {
            return std::nullopt;
        }
        return it->second;
    }
    void SetInt(const std::string& key, int value) { values[key] = value; }
    bool operator==(const IntParameters&) const = default;
};

} // namespace toy
