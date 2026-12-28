#pragma once
#include "KitGameplay/GameplayEffect.h"
#include "../JsonKeys.h"
#include <string>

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
        const auto& type = row.at("type");
        const auto* definition = type.is_string() ? effect::FindDefinition(type.get_ref<const std::string&>()) : nullptr;
        const auto& amount = row.at("amount");
        if (!definition || !amount.is_number_integer() ||
            amount.get<double>() < definition->minimum || amount.get<double>() > definition->maximum)
        {
            throw std::invalid_argument("Invalid gameplay effect");
        }
        effects.push_back({definition->type, amount.get<int>()});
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
    for (const auto& entry : effects)
    {
        data.push_back({{"type",effect::FindDefinition(entry.type)->id},{"amount",entry.amount}});
    }
    return data;
}
} // namespace toy::kit::detail
