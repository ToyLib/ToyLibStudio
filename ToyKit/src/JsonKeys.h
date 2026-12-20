#pragma once

#include "json.hpp"
#include <algorithm>
#include <initializer_list>
#include <stdexcept>
#include <string_view>

namespace toy::kit::detail {

inline void CheckKeys(const nlohmann::json& object, std::initializer_list<std::string_view> allowed)
{
    if (!object.is_object())
    {
        throw std::invalid_argument("expected object");
    }
    for (const auto& [key, value] : object.items())
    {
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end())
        {
            throw std::invalid_argument("unknown key: " + key);
        }
    }
}

} // namespace toy::kit::detail
