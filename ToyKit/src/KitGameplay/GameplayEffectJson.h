#pragma once
#include "KitGameplay/GameplayEffect.h"
#include "../JsonKeys.h"
#include <limits>

namespace toy::kit::detail {
inline std::vector<GameplayEffectDesc> ReadEffects(const nlohmann::json& data)
{
    if (!data.is_array() || data.empty())
    {
        throw std::invalid_argument("Expected nonempty effect array");
    }
    std::vector<GameplayEffectDesc> effects;
    for (const auto& row : data)
    {
        CheckKeys(row, {"type", "amount"});
        const auto& amount = row.at("amount");
        if (row.at("type") != "HealHP" || !amount.is_number_integer() ||
            amount.get<double>() < 1 || amount.get<double>() > std::numeric_limits<int>::max())
        {
            throw std::invalid_argument("Invalid gameplay effect");
        }
        effects.push_back({GameplayEffectType::HealHP, amount.get<int>()});
    }
    return effects;
}

inline nlohmann::json WriteEffects(const std::vector<GameplayEffectDesc>& effects)
{
    if (!effect::Valid(effects))
    {
        throw std::invalid_argument("Invalid gameplay effects");
    }
    auto data = nlohmann::json::array();
    for (const auto& effect : effects)
    {
        data.push_back({{"type","HealHP"},{"amount",effect.amount}});
    }
    return data;
}
} // namespace toy::kit::detail
